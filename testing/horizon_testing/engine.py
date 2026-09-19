"""A minimal synchronous UCI driver.

Knows nothing about Horizon specifically: give it a path to any UCI engine and
it will drive it. The backend's async driver (M8) is the same idea on asyncio;
this one stays synchronous because a match worker has nothing else to do while
an engine thinks.
"""

from __future__ import annotations

import subprocess
from collections import deque
from dataclasses import dataclass


class ProtocolError(RuntimeError):
    """The engine reported that it could not follow along.

    An engine that rejects a move in a `position` command carries on with a
    stale board and answers the next `go` for the wrong position, which shows
    up much later as an inexplicable illegal move. Failing here instead names
    the move that broke it.
    """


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
    def __init__(self, path: str, name: str | None = None, options: dict[str, str] | None = None):
        self.path = path
        self.name = name or path
        self._moves: list[str] = []

        # A rolling transcript of the last exchanges. When an engine returns
        # something impossible, the conversation is what says whether it
        # misunderstood the position or answered a different question.
        self._log: deque[str] = deque(maxlen=60)

        self._p = subprocess.Popen(
            [path],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

        self.send("uci")
        self.expect("uciok")

        for key, value in (options or {}).items():
            self.send(f"setoption name {key} value {value}")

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

            if line.startswith(prefix):
                return line

    def isready(self) -> None:
        self.send("isready")
        self.expect("readyok")

    def new_game(self) -> None:
        self.send("ucinewgame")
        self.isready()

    def quit(self, timeout: float = 5.0) -> None:
        try:
            self.send("quit")
            self._p.wait(timeout=timeout)
        except (EngineDied, subprocess.TimeoutExpired):
            self._p.kill()

    # -- commands ----------------------------------------------------------
    def set_position(self, moves: list[str]) -> None:
        self._moves = list(moves)
        self.send("position startpos" + (" moves " + " ".join(moves) if moves else ""))

    def best_move(self, moves: list[str], go: str) -> str:
        self.set_position(moves)
        self.send(go)
        best = self.expect("bestmove").split()[1]

        # Synchronise before returning. One `go` must produce exactly one
        # `bestmove`: if a second one is waiting, this driver is reading each
        # answer one command late, and every move from here on belongs to a
        # position two plies old. That failure is otherwise invisible until
        # the stale move happens to be illegal, hundreds of games later.
        self.send("isready")
        while True:
            line = self._p.stdout.readline()
            if not line:
                raise self._died()

            line = line.strip()
            self._log.append(f"<< {line[:120]}")

            if line.startswith("readyok"):
                return best

            if line.startswith("bestmove"):
                raise ProtocolError(
                    f"{self.name} ({self.path}) sent two bestmove lines for one go\n"
                    f"  first:  {best}\n"
                    f"  second: {line}\n"
                    f"  moves:  {' '.join(self._moves)}\n"
                    f"  transcript:\n{self.transcript()}"
                )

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
            line = self._p.stdout.readline()
            if not line:
                raise self._died()

            line = line.strip()
            self._log.append(f"<< {line[:120]}")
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
