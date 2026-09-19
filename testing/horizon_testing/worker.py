"""A worker: claims pairs from the store, plays them, records what happened.

The loop is deliberately dull. All the care is in two places.

**Claim small batches.** A worker that claims a thousand pairs keeps a test
running long after it could have stopped, because the sequential decision can
only be made from results that have been *recorded*. Batches of a couple of
pairs per core mean a test stops within seconds of being entitled to.

**Give work back.** If a worker stops in the middle of a batch -- because the
test was decided by someone else, or because an engine crashed -- the pairs it
claimed but did not play are handed back to the queue. Without that, a test
that is resumed later would have gaps in its pair indices, and gaps are how a
paired experiment turns into an unpaired one.
"""

from __future__ import annotations

import time

from .book import openings_for
from .cli import DEFAULT_BOOK
from .match import MatchResult
from .pool import PoolConfig, iter_pairs
from .store import Store, Test


def batch_size(concurrency: int) -> int:
    """Enough to keep every core busy while a claim is in flight, no more."""
    return max(2, concurrency * 2)


def decide(store: Store, test: Test) -> str:
    """Recompute the test from its pair log and record any decision.

    Recomputed from the log every time rather than tracked incrementally:
    results arrive from several workers out of order, and the only view that
    is certainly correct is the one built from what has actually been stored.
    """
    penta, illegal, crashes, _ = store.results(test.id)

    if illegal or crashes:
        store.set_state(test.id, "finished", "engine failed")
        return "engine failed"

    status = test.sprt.status(penta)
    if status.decided:
        store.set_state(test.id, "finished", status.verdict)
        return status.verdict

    if penta.pairs >= test.max_pairs:
        store.set_state(test.id, "finished", "no decision")
        return "no decision"

    return "continue"


def run_batch(
    store: Store,
    test: Test,
    openings: range,
    concurrency: int,
    worker_id: str,
    book_path: str = "",
    on_pair=None,
) -> MatchResult:
    """Play one claimed range of openings and record every pair."""
    lines = openings_for(test.book or book_path or DEFAULT_BOOK, test.id, openings)

    config = PoolConfig(
        engine_a=test.engine_a,
        engine_b=test.engine_b,
        go=test.go,
        referee_path=test.referee or None,
        options_a=test.options_a,
        options_b=test.options_b,
    )

    result = MatchResult()
    recorded: set[int] = set()

    # `iter_pairs` rather than `run_pairs`, because the store wants the pairs
    # one at a time: the pair log is what makes a result auditable and what
    # lets a test be recomputed after the fact from what was actually played.
    for position, pair in iter_pairs(config, lines, concurrency):
        opening = openings.start + position

        store.record_pair(
            test.id,
            opening,
            points=pair.points,
            games=pair.games,
            illegal=pair.illegal,
            crashes=pair.crashes,
            endings=dict(pair.endings),
            failures="\n\n".join(pair.failures),
            worker=worker_id,
        )

        recorded.add(opening)
        result.add(pair)
        if on_pair:
            on_pair(len(recorded), len(lines), result)

        if pair.crashes:
            break
        if decide(store, test) != "continue":
            break

    # Hand back what was claimed and not played. Pairs finish out of order,
    # so only the unbroken run from the start of the range is certainly done;
    # giving back from there may re-offer a pair that was already played,
    # which the pair log absorbs because it is keyed on the opening index.
    unplayed = openings.start
    while unplayed in recorded:
        unplayed += 1
    if unplayed < openings.stop:
        store.release(test.id, range(unplayed, openings.stop))

    return result


def serve(
    store: Store,
    concurrency: int,
    poll_seconds: float = 5.0,
    once: bool = False,
    on_claim=None,
    on_pair=None,
    on_decision=None,
) -> None:
    """Take work until there is none, and then keep asking."""
    worker_id = store.register_worker(concurrency)
    batch = batch_size(concurrency)

    while True:
        claimed = store.claim(batch)

        if claimed is None:
            if once:
                return
            store.heartbeat(worker_id)
            time.sleep(poll_seconds)
            continue

        test, openings = claimed
        if on_claim:
            on_claim(test, openings)

        result = run_batch(store, test, openings, concurrency, worker_id, on_pair=on_pair)
        store.heartbeat(worker_id, pairs_done=result.pairs)

        verdict = decide(store, test)
        if verdict != "continue" and on_decision:
            on_decision(test, verdict)

        if once and verdict != "continue":
            return
