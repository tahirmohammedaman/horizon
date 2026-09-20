"""An asynchronous UCI driver.

The synchronous sibling in `testing/horizon_testing/engine.py` is what a match
worker wants: it has nothing to do while an engine thinks. A web backend has
the opposite problem -- dozens of sessions, every one of them mostly waiting --
so this one is asyncio throughout and streams `info` lines to a callback as
they arrive rather than collecting them.

It knows nothing about Horizon. Anything that speaks UCI can be driven by it,
which is what makes "plug in Stockfish later" a config row rather than code
(SPEC §11). The three non-standard commands it uses -- `status`, `moves` and
`eval` -- are asked for only when the caller asks for them, so an engine
without them still plays.
"""

from __future__ import annotations

import asyncio
import shlex
from dataclasses import dataclass, field
from typing import Awaitable, Callable, Iterable, Sequence

# An engine that has not answered in this long is not going to.
HANDSHAKE_TIMEOUT = 10.0
READY_TIMEOUT = 10.0


class EngineError(RuntimeError):
    """The engine could not be driven any further."""


class EngineDied(EngineError):
    """The process exited while we were talking to it.

    A negative return code is a signal, which means a crash, which means a bug
    in the engine rather than in the conversation. Keeping the distinction is
    the difference between "restart it" and "this is a finding".
    """

    def __init__(self, name: str, returncode: int | None, context: str = "") -> None:
        if returncode is None:
            how = "vanished"
        elif returncode < 0:
            how = f"killed by signal {-returncode}"
        else:
            how = f"exited with status {returncode}"
        super().__init__(f"{name} {how}" + (f" ({context})" if context else ""))
        self.returncode = returncode


class ProtocolError(EngineError):
    """The engine said something that cannot be true.

    Most usefully: two `bestmove` lines for one `go`. That one is worth its own
    detector because the failure it causes is silent -- every later answer is
    read one command late, so the engine plays moves from a position two plies
    old until one of them happens to be illegal. It cost a debugging session
    once already (D23).
    """


# ---------------------------------------------------------------------------
# What the engine tells us
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Info:
    """One `info` line from a search in progress."""

    depth: int = 0
    seldepth: int = 0
    score_cp: int | None = None
    mate: int | None = None
    nodes: int = 0
    nps: int = 0
    hashfull: int = 0
    time_ms: int = 0
    pv: tuple[str, ...] = ()

    @property
    def decisive(self) -> bool:
        return self.mate is not None

    def as_dict(self) -> dict:
        return {
            "depth": self.depth,
            "seldepth": self.seldepth,
            "scoreCp": self.score_cp,
            "mate": self.mate,
            "nodes": self.nodes,
            "nps": self.nps,
            "hashfull": self.hashfull,
            "timeMs": self.time_ms,
            "pv": list(self.pv),
        }


@dataclass(frozen=True)
class SearchResult:
    """A completed `go`: the move, and the last thing the engine said about it."""

    best: str
    info: Info


@dataclass(frozen=True)
class LegalMove:
    uci: str
    san: str


@dataclass(frozen=True)
class Status:
    """The engine's own view of the position; the `status` UCI extension (D18).

    Terminal-state detection lives in the engine because it is a rules
    question, and the engine is the only component allowed to answer one (D5).
    """

    side_to_move: str
    legal: int
    check: bool
    result: str  # none | checkmate | stalemate | draw-fifty | draw-material | draw-repetition
    fen: str

    @property
    def over(self) -> bool:
        return self.result != "none"

    def as_dict(self) -> dict:
        return {
            "sideToMove": self.side_to_move,
            "legal": self.legal,
            "check": self.check,
            "result": self.result,
            "fen": self.fen,
        }


InfoHandler = Callable[[Info], None | Awaitable[None]]


# ---------------------------------------------------------------------------
# Parsing
# ---------------------------------------------------------------------------


def parse_info(line: str) -> Info | None:
    """One `info` line, or None for the ones that carry no search data.

    `info string ...` is a free-text channel -- the engine uses it for bench
    output and for complaints about bad input -- and has no fields worth
    reading here.
    """
    fields = line.split()
    if len(fields) < 2 or fields[0] != "info" or fields[1] == "string":
        return None

    values: dict[str, int] = {}
    score_cp: int | None = None
    mate: int | None = None
    pv: tuple[str, ...] = ()

    i = 1
    while i < len(fields):
        token = fields[i]
        if token == "pv":
            pv = tuple(fields[i + 1 :])
            break
        if token == "score" and i + 2 < len(fields):
            kind, raw = fields[i + 1], fields[i + 2]
            try:
                if kind == "mate":
                    mate, score_cp = int(raw), None
                elif kind == "cp":
                    score_cp, mate = int(raw), None
            except ValueError:
                pass
            i += 3
            continue
        if token in ("depth", "seldepth", "nodes", "nps", "hashfull", "time"):
            try:
                values[token] = int(fields[i + 1])
            except (IndexError, ValueError):
                pass
            i += 2
            continue
        i += 1

    if not values and score_cp is None and mate is None and not pv:
        return None

    return Info(
        depth=values.get("depth", 0),
        seldepth=values.get("seldepth", 0),
        score_cp=score_cp,
        mate=mate,
        nodes=values.get("nodes", 0),
        nps=values.get("nps", 0),
        hashfull=values.get("hashfull", 0),
        time_ms=values.get("time", 0),
        pv=pv,
    )


def parse_status(line: str) -> Status:
    fields = line.split()
    kv = dict(zip(fields[1::2], fields[2::2]))

    # The FEN is last and contains spaces, so it comes off the raw line rather
    # than out of the key/value zip.
    fen = line.split(" fen ", 1)[1].strip() if " fen " in line else ""

    return Status(
        side_to_move=kv.get("sidetomove", "white"),
        legal=int(kv.get("legal", 0)),
        check=kv.get("check") == "true",
        result=kv.get("result", "none"),
        fen=fen,
    )


def parse_moves(line: str) -> list[LegalMove]:
    out: list[LegalMove] = []
    for token in line.split()[2:]:  # "moves", count, then uci:san pairs
        uci, _, san = token.partition(":")
        out.append(LegalMove(uci=uci, san=san or uci))
    return out


# ---------------------------------------------------------------------------
# Limits
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Limits:
    """What to put after `go`.

    Every field is optional and only the ones that are set are sent, so this
    doubles as the API's notion of a time control without a translation layer.
    """

    depth: int | None = None
    nodes: int | None = None
    movetime_ms: int | None = None
    wtime_ms: int | None = None
    btime_ms: int | None = None
    winc_ms: int | None = None
    binc_ms: int | None = None
    infinite: bool = False

    def to_command(self) -> str:
        parts = ["go"]
        for keyword, value in (
            ("depth", self.depth),
            ("nodes", self.nodes),
            ("movetime", self.movetime_ms),
            ("wtime", self.wtime_ms),
            ("btime", self.btime_ms),
            ("winc", self.winc_ms),
            ("binc", self.binc_ms),
        ):
            if value is not None:
                parts += [keyword, str(int(value))]
        if self.infinite:
            parts.append("infinite")
        return " ".join(parts) if len(parts) > 1 else "go depth 1"


# ---------------------------------------------------------------------------
# The engine
# ---------------------------------------------------------------------------


@dataclass
class EngineConfig:
    """Everything needed to start and identify one engine.

    `command` is a shell-style string so a config row can carry arguments --
    a net file, a mode, a thread count -- without a separate list field.
    """

    name: str
    command: str
    options: dict[str, str] = field(default_factory=dict)

    def argv(self) -> list[str]:
        return shlex.split(self.command)


class Engine:
    """One UCI engine process, driven asynchronously.

    Commands that read a reply hold `_lock` for the whole exchange, so two
    callers cannot interleave their answers. `stop` deliberately does not take
    it: it is a write to a search already running, and waiting for the lock
    would mean waiting for the search it is trying to interrupt.
    """

    def __init__(self, config: EngineConfig) -> None:
        self.config = config
        self.id_name = config.name
        self.options_available: dict[str, str] = {}
        self._proc: asyncio.subprocess.Process | None = None
        self._lock = asyncio.Lock()
        self._searching = False

    # -- lifecycle ---------------------------------------------------------
    @classmethod
    async def start(cls, config: EngineConfig) -> "Engine":
        engine = cls(config)
        await engine._spawn()
        return engine

    async def _spawn(self) -> None:
        argv = self.config.argv()
        if not argv:
            raise EngineError(f"{self.config.name}: empty engine command")

        self._proc = await asyncio.create_subprocess_exec(
            *argv,
            stdin=asyncio.subprocess.PIPE,
            stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.DEVNULL,
        )

        async with self._lock:
            self._send("uci")
            async with asyncio.timeout(HANDSHAKE_TIMEOUT):
                while True:
                    line = await self._readline()
                    if line.startswith("id name "):
                        self.id_name = line[len("id name ") :].strip()
                    elif line.startswith("option name "):
                        rest = line[len("option name ") :]
                        name = rest.split(" type ", 1)[0].strip()
                        self.options_available[name] = rest
                    elif line == "uciok":
                        break

            for key, value in self.config.options.items():
                self._send(f"setoption name {key} value {value}")
            await self._isready()

    @property
    def alive(self) -> bool:
        return self._proc is not None and self._proc.returncode is None

    async def quit(self) -> None:
        if self._proc is None:
            return
        try:
            if self.alive:
                self._send("quit")
                async with asyncio.timeout(3.0):
                    await self._proc.wait()
        except (EngineError, TimeoutError, ProcessLookupError):
            pass
        finally:
            if self._proc.returncode is None:
                try:
                    self._proc.kill()
                except ProcessLookupError:
                    pass
                await self._proc.wait()

    # -- protocol primitives ----------------------------------------------
    def _send(self, line: str) -> None:
        if self._proc is None or self._proc.stdin is None or not self.alive:
            raise EngineDied(self.config.name, self._proc.returncode if self._proc else None)
        try:
            self._proc.stdin.write((line + "\n").encode())
        except (BrokenPipeError, ConnectionResetError):
            raise EngineDied(self.config.name, self._proc.returncode) from None

    async def _readline(self) -> str:
        assert self._proc is not None and self._proc.stdout is not None
        raw = await self._proc.stdout.readline()
        if not raw:
            await self._proc.wait()
            raise EngineDied(self.config.name, self._proc.returncode, "stdout closed")

        line = raw.decode(errors="replace").strip()
        if line.startswith("info string illegal move"):
            raise ProtocolError(f"{self.config.name} rejected a move it was told to play: {line}")
        return line

    async def _expect(self, prefix: str, timeout: float | None = None) -> str:
        async with asyncio.timeout(timeout):
            while True:
                line = await self._readline()
                if line.startswith(prefix):
                    return line

    async def _isready(self) -> None:
        self._send("isready")
        await self._expect("readyok", READY_TIMEOUT)

    # -- commands ----------------------------------------------------------
    async def new_game(self) -> None:
        async with self._lock:
            self._send("ucinewgame")
            await self._isready()

    async def set_option(self, name: str, value: str | int) -> None:
        async with self._lock:
            self._send(f"setoption name {name} value {value}")
            await self._isready()

    def _position_command(self, fen: str | None, moves: Sequence[str]) -> str:
        head = "position startpos" if fen in (None, "startpos") else f"position fen {fen}"
        return head + (" moves " + " ".join(moves) if moves else "")

    async def status(self, fen: str | None = None, moves: Sequence[str] = ()) -> Status:
        async with self._lock:
            self._send(self._position_command(fen, moves))
            self._send("status")
            return parse_status(await self._expect("status ", READY_TIMEOUT))

    async def legal_moves(self, fen: str | None = None, moves: Sequence[str] = ()) -> list[LegalMove]:
        async with self._lock:
            self._send(self._position_command(fen, moves))
            self._send("moves")
            return parse_moves(await self._expect("moves ", READY_TIMEOUT))

    async def evaluate(self, fen: str | None = None, moves: Sequence[str] = ()) -> int:
        """The static evaluation, in centipawns from the side to move's view."""
        async with self._lock:
            self._send(self._position_command(fen, moves))
            self._send("eval")
            line = await self._expect("evaluation ", READY_TIMEOUT)
            return int(line.split()[1])

    async def search(
        self,
        limits: Limits,
        fen: str | None = None,
        moves: Sequence[str] = (),
        on_info: InfoHandler | None = None,
        timeout: float | None = None,
    ) -> SearchResult:
        """Run one `go` and return its `bestmove`.

        `on_info` is called for every `info` line with search data in it, which
        is what the Watch page's eval bar and PV are made of.
        """
        async with self._lock:
            self._send(self._position_command(fen, moves))
            self._send(limits.to_command())
            self._searching = True
            try:
                return await self._collect(on_info, timeout)
            finally:
                self._searching = False

    async def _collect(self, on_info: InfoHandler | None, timeout: float | None) -> SearchResult:
        last = Info()
        try:
            async with asyncio.timeout(timeout):
                while True:
                    line = await self._readline()

                    if line.startswith("bestmove"):
                        parts = line.split()
                        best = parts[1] if len(parts) > 1 else "0000"
                        break

                    info = parse_info(line)
                    if info is not None:
                        last = info
                        if on_info is not None:
                            result = on_info(info)
                            if asyncio.iscoroutine(result):
                                await result
        except TimeoutError:
            # A search that overran its own limit is either wedged or ignoring
            # the limit. Either way `stop` is the protocol's answer, and the
            # engine still owes us exactly one bestmove.
            self._send("stop")
            async with asyncio.timeout(READY_TIMEOUT):
                line = await self._expect("bestmove")
            best = line.split()[1] if len(line.split()) > 1 else "0000"

        # One `go`, one `bestmove`. A second one waiting here means every
        # answer from now on is read one command late -- silent until a stale
        # move turns out to be illegal, hundreds of moves later.
        self._send("isready")
        async with asyncio.timeout(READY_TIMEOUT):
            while True:
                line = await self._readline()
                if line.startswith("readyok"):
                    return SearchResult(best=best, info=last)
                if line.startswith("bestmove"):
                    raise ProtocolError(
                        f"{self.config.name} sent two bestmove lines for one go "
                        f"(first {best}, then {line})"
                    )

    def stop(self) -> None:
        """Interrupt a search in progress. Safe to call when none is running."""
        if self.alive and self._searching:
            try:
                self._send("stop")
            except EngineError:
                pass


async def quit_all(engines: Iterable[Engine]) -> None:
    await asyncio.gather(*(e.quit() for e in engines), return_exceptions=True)
