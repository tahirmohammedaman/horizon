"""Run game pairs across several cores, streaming results as they finish.

Two requirements shape this, and neither is met by a plain process pool.

**Results must stream.** A sequential test decides when it has seen enough,
so the caller has to see each pair as it lands, not a list at the end.

**Stopping must actually stop.** A standard pool's feeder thread drains the
whole task iterable into an unbounded queue immediately, so "stop early"
would still play every remaining pair. Here the task queue is bounded at a
couple of tasks per worker, so a decision costs at most that many extra pairs
-- and those are still counted, because throwing away games that have already
been played to avoid admitting they exist is how a sequential test acquires a
bias.

Each worker owns three engine processes for its whole life: A, B and a
referee. Starting them per pair would cost more than the games do at short
time controls, and it would also throw away the transposition table between
pairs, which is a behaviour change, not just a slowdown.
"""

from __future__ import annotations

import multiprocessing as mp
import os
import queue
import time
from dataclasses import dataclass

from .engine import Engine, EngineDied
from .match import Adjudication, MatchResult, PairResult, play_pair

# Bounded so that stopping early wastes at most this many pairs per worker.
QUEUE_DEPTH = 2

_STOP = None


def _command(spec: str | tuple[str, ...]) -> str | list[str]:
    """A PoolConfig is frozen and shared with subprocesses, so commands with
    arguments are held as tuples; the driver wants a list."""
    return spec if isinstance(spec, str) else list(spec)


@dataclass(frozen=True)
class PoolConfig:
    engine_a: str | tuple[str, ...]
    engine_b: str | tuple[str, ...]
    go: str
    referee_path: str | tuple[str, ...] | None = None
    options_a: dict[str, str] | None = None
    options_b: dict[str, str] | None = None
    adjudication: Adjudication | None = None


def _worker(config: PoolConfig, tasks, results) -> None:
    """One worker: three engines, then pairs until told to stop."""
    try:
        referee = Engine(_command(config.referee_path or config.engine_a), name="referee")
        a = Engine(_command(config.engine_a), name="A", options=config.options_a)
        b = Engine(_command(config.engine_b), name="B", options=config.options_b)
    except Exception as e:  # noqa: BLE001 - reported to the parent, not swallowed
        results.put(("startup", os.getpid(), str(e)))
        return

    try:
        while True:
            task = tasks.get()
            if task is _STOP:
                return

            index, opening = task

            try:
                pair = play_pair(a, b, opening, referee, config.go, config.adjudication)
            except EngineDied as e:
                # The engines are gone; this worker cannot continue. Report
                # the crash and leave -- the parent decides what that means
                # for the run as a whole.
                crashed = PairResult(crashes=1, failures=[str(e)])
                results.put(("pair", index, crashed))
                return

            results.put(("pair", index, pair))
    finally:
        for engine in (a, b, referee):
            try:
                engine.quit()
            except Exception:  # noqa: BLE001 - shutdown is best effort
                pass


def iter_pairs(
    config: PoolConfig,
    openings: list[list[str]],
    concurrency: int,
):
    """Yield `(index, PairResult)` as workers finish them, in completion order.

    The index is the position in `openings` that the pair was played from,
    and it is yielded because completion order is not submission order: a
    caller that assumed otherwise would file every result under the wrong
    opening, which is invisible in the score and fatal to anything that
    wants to replay a game.

    Close the generator (break out of the loop) to stop early; the workers
    are shut down and their engines quit on the way out.
    """
    if concurrency < 1:
        raise ValueError("concurrency must be at least one")

    ctx = mp.get_context("fork")
    tasks: mp.Queue = ctx.Queue(maxsize=concurrency * QUEUE_DEPTH)
    results: mp.Queue = ctx.Queue()

    workers = [
        ctx.Process(target=_worker, args=(config, tasks, results), daemon=True)
        for _ in range(concurrency)
    ]
    for worker in workers:
        worker.start()

    pending = 0
    next_task = 0
    crashes_seen = 0

    try:
        while True:
            # Top up the queue without blocking, so that results keep flowing
            # even while every worker is busy.
            while next_task < len(openings) and pending < concurrency * QUEUE_DEPTH:
                try:
                    tasks.put_nowait((next_task, openings[next_task]))
                except queue.Full:
                    break
                next_task += 1
                pending += 1

            if pending == 0:
                return  # every opening has been played

            try:
                kind, index, payload = results.get(timeout=1.0)
            except queue.Empty:
                if any(worker.is_alive() for worker in workers):
                    continue

                # Every worker has gone. If they went because the engines
                # they were driving died, that is the finding and it has
                # already been reported as a crashed pair -- stop here and
                # let the caller see it. Workers that vanish without ever
                # saying why are a different matter, and silence about them
                # would be the harness hiding its own failure.
                if crashes_seen:
                    return
                raise EngineDied(
                    "pool", str(config.engine_a), None, "every worker exited without reporting"
                ) from None

            if kind == "startup":
                raise EngineDied(
                    "pool", str(config.engine_a), None, f"worker failed to start: {payload}"
                )

            pending -= 1
            crashes_seen += payload.crashes
            yield index, payload
    finally:
        # Drain, then a stop token for every worker. Draining first matters:
        # a worker blocked on a full task queue never reaches its token.
        try:
            while True:
                tasks.get_nowait()
        except queue.Empty:
            pass

        for _ in workers:
            try:
                tasks.put_nowait(_STOP)
            except queue.Full:
                pass

        # A worker that finishes a pair after the stop puts it on `results`,
        # and a process cannot exit while its queue holds data nobody reads.
        # Joined one at a time without reading, each such worker sat out its
        # whole timeout (G11: two minutes after the last game). So keep
        # reading while waiting, with one grace period for the whole pool.
        deadline = time.monotonic() + 10.0
        for worker in workers:
            while worker.is_alive() and time.monotonic() < deadline:
                try:
                    while True:
                        results.get_nowait()
                except queue.Empty:
                    pass
                worker.join(timeout=0.1)
            if worker.is_alive():
                worker.terminate()


def run_pairs(
    config: PoolConfig,
    openings: list[list[str]],
    concurrency: int,
    on_pair=None,
    should_stop=None,
    continue_on_crash: bool = False,
    on_games=None,
) -> MatchResult:
    """Play openings in parallel, optionally stopping when `should_stop` says so.

    `should_stop(result)` is consulted after every pair and is how the
    sequential test ends a run. `on_pair(done, total, result)` is for
    progress reporting. `on_games(index, pair)` receives every pair as it
    lands, with `pair.records` holding its games, for anything that wants
    the moves rather than the score.

    A crash ends the run by default. Once an engine has died, every later
    pair is suspect, and the useful thing is to put the crash report in front
    of whoever is watching now rather than after the remaining hour of games.
    """
    result = MatchResult()
    started = time.time()

    for done, (index, pair) in enumerate(iter_pairs(config, openings, concurrency), start=1):
        for failure in pair.failures:
            print(failure, flush=True)

        if on_games:
            on_games(index, pair)

        result.add(pair)
        result.seconds = time.time() - started

        if on_pair:
            on_pair(done, len(openings), result)

        if result.crashes and not continue_on_crash:
            break

        if should_stop and should_stop(result):
            break

    result.seconds = time.time() - started
    return result
