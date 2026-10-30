"""A minimal synchronous UCI driver.

Knows nothing about Horizon specifically: give it a path to any UCI engine and
it will drive it. The backend's async driver (M8) is the same idea on asyncio;
this one stays synchronous because a match worker has nothing else to do while
an engine thinks.
"""

from __future__ import annotations

import subprocess
import time
from collections import deque
from dataclasses import dataclass


class ProtocolError(RuntimeError):
    """The engine reported that it could not follow along.

    An engine that rejects a move in a `position` command carries on with a
    stale board and answers the next `go` for the wrong position, which shows
    up much later as an inexplicable illegal move. Failing here instead names
    the move that broke it.
    """


class OptionRefused(ProtocolError):
    """The engine did not take an option it was given.

    A UCI engine refuses an option by saying so on stdout and carrying on,
    and nothing in the protocol makes that an error. In G13 HorizonNN was
    given `EvalMode=NNUE` before `EvalFile`, answered "needs a net", and
    played half a rating scout as HorizonClassic. A match is only worth its
    games if both engines are the engines on the label, so a refusal stops
    the run before the first move.
    """


# What an engine may say in reply to a `setoption` it accepted. Anything else
# is read as a refusal: an unknown reply that stops a run costs a minute, and
# an unknown refusal that doesn't cost G13 a scout. Horizon acknowledges a net
# and an eval mode; Stockfish reports its threads and its net.
ACKNOWLEDGEMENTS = (
    "info string loaded net ",
    "info string eval ",
    "info string Using ",
    "info string Available processors",
    "info string NNUE evaluation using",
    "info string Network replica",
)


class EngineDied(RuntimeError):
    """The process exited while we were talking to it.

    Carries the exit status, because a signal and a clean exit mean very
    different things: a negative return code is a crash, and a crash found by
    the match runner is a real bug in the engine.
    """

    def __init__(self, name: str, path: str, returncode: int | None, context: str = "") -> None:
        if returncode is None:
            how = "still running but unreadable"
        elif returncode < 0:
            how = f"killed by signal {-returncode}"
        else:
            how = f"exited with status {returncode}"

        super().__init__(f"{name} ({path}) {how}" + (f"\n{context}" if context else ""))
        self.returncode = returncode


@dataclass(frozen=True)
class Analysis:
    """A completed search: the move, and what the engine thought of it."""

    best: str
    score: int | None  # centipawns, from the side to move's point of view
    mate: int | None  # moves to mate, signed; set instead of `score`
    depth: int
    ms: int = 0  # wall time from `go` to `bestmove`, as the harness saw it

    @property
    def decisive(self) -> bool:
        return self.mate is not None


@dataclass(frozen=True)
class Status:
    """The engine's own view of the position; see the `status` UCI extension."""

    side_to_move: str
    legal: int
    check: bool
    result: str  # none | checkmate | stalemate | draw-fifty | draw-material | draw-repetition
    fen: str

    @property
    def over(self) -> bool:
        return self.result != "none"


class Engine:
    """A UCI engine process.

    `command` is a path, or a path with arguments as a list. Arguments are
    supported because engines that need them exist -- a network file, a
    thread count, a mode -- and because the harness's own tests drive a
    deliberately broken engine that takes its failure mode that way.
    """

    def __init__(
        self,
        command: str | list[str],
        name: str | None = None,
        options: dict[str, str] | None = None,
    ):
        self.command = [command] if isinstance(command, str) else list(command)
        self.path = " ".join(self.command)
        self.name = name or self.path
        self._moves: list[str] = []

        # A rolling transcript of the last exchanges. When an engine returns
        # something impossible, the conversation is what says whether it
        # misunderstood the position or answered a different question.
        self._log: deque[str] = deque(maxlen=60)

        self._p = subprocess.Popen(
            self.command,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

        self.send("uci")
        self.expect("uciok")

        try:
            for key, value in (options or {}).items():
                self.set_option(key, value)
        except OptionRefused:
            self.quit()
            raise

        self.isready()

    # -- protocol ----------------------------------------------------------
    def transcript(self) -> str:
        return "\n".join(f"    {line}" for line in self._log)

    def send(self, line: str) -> None:
        self._log.append(f">> {line[:120]}")
        try:
            self._p.stdin.write(line + "\n")
            self._p.stdin.flush()
        except (BrokenPipeError, ValueError):
            raise self._died() from None

    def expect(self, prefix: str) -> str:
        while True:
            line = self._readline()
            if line.startswith(prefix):
                return line

    def isready(self) -> None:
        self.send("isready")
        self.expect("readyok")

    def set_option(self, key: str, value: str) -> None:
        """Set one option and read the engine's reply to it, up to `readyok`.

        Raises OptionRefused when the reply is anything but an
        acknowledgement. `EvalMode` must also be confirmed: Horizon answers
        `info string eval NNUE net <hash>` when it really switched, and an
        engine that stays silent has not.
        """
        self.send(f"setoption name {key} value {value}")
        self.send("isready")

        replies: list[str] = []
        while True:
            line = self._readline()
            if line.startswith("readyok"):
                break
            if line:
                replies.append(line)

        refused = [r for r in replies
                   if (r.startswith("info string") or r.startswith("No such option"))
                   and not r.startswith(ACKNOWLEDGEMENTS)]

        if key == "EvalMode" and not any(r.startswith(f"info string eval {value}")
                                         for r in replies):
            refused.append(f"(no 'info string eval {value}' confirmation)")

        if refused:
            raise OptionRefused(
                f"{self.name} ({self.path}) refused option {key}={value}:\n"
                + "".join(f"  {r}\n" for r in refused)
                + f"  transcript:\n{self.transcript()}"
            )

    def new_game(self) -> None:
        self.send("ucinewgame")
        self.isready()

    def quit(self, timeout: float = 5.0) -> None:
        try:
            self.send("quit")
            self._p.wait(timeout=timeout)
        except (EngineDied, subprocess.TimeoutExpired):
            self._p.kill()
        finally:
            # Close the pipes explicitly. A worker process that exits with
            # them open prints a ResourceWarning from the interpreter's own
            # shutdown, which is noise in a log whose whole value is that
            # anything unusual in it means something.
            for stream in (self._p.stdin, self._p.stdout):
                try:
                    if stream is not None:
                        stream.close()
                except Exception:  # noqa: BLE001 - shutdown is best effort
                    pass

    # -- commands ----------------------------------------------------------
    def set_position(self, moves: list[str]) -> None:
        self._moves = list(moves)
        self.send("position startpos" + (" moves " + " ".join(moves) if moves else ""))

    def best_move(self, moves: list[str], go: str) -> str:
        return self.analyse(moves, go).best

    def analyse(self, moves: list[str], go: str) -> "Analysis":
        """Search a position and return the move together with its score.

        The score comes from the last `info` line before `bestmove`, which is
        the completed iteration's. With several lines (`multipv`), only the
        first is the engine's main line: Stockfish at a limited strength
        searches four and reports them all, and the fourth line's score is
        not the move it plays. The time is measured here, from sending `go`
        to reading `bestmove`, because that is what a clock charges.
        """
        self.set_position(moves)
        self.send(go)
        started = time.monotonic()

        score: int | None = None
        mate: int | None = None
        depth = 0

        while True:
            line = self._readline()

            if line.startswith("info ") and " score " in line:
                fields = line.split()
                if "multipv" in fields and fields[fields.index("multipv") + 1] != "1":
                    continue
                kind = fields[fields.index("score") + 1]
                value = int(fields[fields.index("score") + 2])
                if kind == "mate":
                    mate, score = value, None
                else:
                    score, mate = value, None
                if "depth" in fields:
                    depth = int(fields[fields.index("depth") + 1])

            elif line.startswith("bestmove"):
                best = line.split()[1]
                ms = round(1000 * (time.monotonic() - started))
                break

        # Synchronise before returning. One `go` must produce exactly one
        # `bestmove`: if a second one is waiting, this driver is reading each
        # answer one command late, and every move from here on belongs to a
        # position two plies old. That failure is otherwise invisible until
        # the stale move happens to be illegal, hundreds of games later.
        self.send("isready")
        while True:
            line = self._readline()

            if line.startswith("readyok"):
                return Analysis(best=best, score=score, mate=mate, depth=depth, ms=ms)

            if line.startswith("bestmove"):
                raise ProtocolError(
                    f"{self.name} ({self.path}) sent two bestmove lines for one go\n"
                    f"  first:  {best}\n"
                    f"  second: {line}\n"
                    f"  moves:  {' '.join(self._moves)}\n"
                    f"  transcript:\n{self.transcript()}"
                )

    def _readline(self) -> str:
        """One line from the engine, logged, with the two protocol failures
        that are worth naming raised as themselves rather than reported as a
        mysterious illegal move much later."""
        line = self._p.stdout.readline()
        if not line:
            raise self._died()

        line = line.strip()
        self._log.append(f"<< {line[:120]}")

        if line.startswith("info string illegal move"):
            raise ProtocolError(
                f"{self.name} ({self.path}) rejected a move it was told to play:\n"
                f"  {line}\n"
                f"  moves: {' '.join(self._moves)}\n"
                f"  transcript:\n{self.transcript()}"
            )

        return line

    def status(self, moves: list[str]) -> Status:
        self.set_position(moves)
        self.send("status")

        fields = self.expect("status ").split()
        kv = dict(zip(fields[1::2], fields[2::2]))

        # The FEN is the last field and contains spaces, so it is recovered
        # from the raw line rather than the key/value zip.
        raw = " ".join(fields)
        fen = raw.split(" fen ", 1)[1] if " fen " in raw else ""

        return Status(
            side_to_move=kv.get("sidetomove", "white"),
            legal=int(kv.get("legal", 0)),
            check=kv.get("check") == "true",
            result=kv.get("result", "none"),
            fen=fen,
        )

    def legal_moves(self, moves: list[str]) -> list[str]:
        """The legal moves, taken from `perft 1`'s per-move breakdown."""
        self.set_position(moves)
        self.send("perft 1")

        out: list[str] = []
        while True:
            line = self._readline()
            if line.startswith("nodes "):
                return out
            if line and ":" in line and not line.startswith("info"):
                out.append(line.split(":")[0].strip())

    # -- internals ---------------------------------------------------------
    def _died(self) -> EngineDied:
        try:
            self._p.wait(timeout=5)
        except subprocess.TimeoutExpired:
            pass

        context = "  after: " + " ".join(self._moves) if self._moves else ""
        return EngineDied(self.name, self.path, self._p.returncode, context)
