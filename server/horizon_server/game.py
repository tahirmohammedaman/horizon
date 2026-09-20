"""Live game sessions.

A session is one game in progress: the move list, the clocks, the engines
playing it, and the subscribers watching. Two shapes, one implementation --
`play` has a human on one side and `watch` has engines on both.

**This module decides no chess rules.** After every move it asks the engine
what the position is (`status`) and what can be played from it (`moves`), and
a move from a client is legal exactly when it appears in that list. There is
one rules implementation in the project and it is the perft-verified one
(D5, D18). The temptation this resists is real: "is the game over?" feels like
orchestration right up to the moment there are two answers to it.
"""

from __future__ import annotations

import asyncio
import contextlib
import time
import uuid
from dataclasses import dataclass, field
from datetime import datetime, timezone
from typing import Any, Awaitable, Callable, Literal

from . import pgn
from .config import Settings, settings as default_settings
from .pool import EnginePool
from .uci import Engine, EngineError, Info, LegalMove, Limits, Status

Color = Literal["white", "black"]
Mode = Literal["play", "watch"]

# Levels are a node cap, which is the honest way to weaken a search: it thinks
# less rather than playing a move it knows is worse.
#
# SPEC §12 also asks for deliberate suboptimal selection from a root MultiPV,
# which makes a weak engine blunder the way a weak player does instead of
# simply playing shallow. The search has no MultiPV yet, so that half is owed.
LEVELS: dict[int, int] = {
    1: 1_000,
    2: 4_000,
    3: 15_000,
    4: 60_000,
    5: 250_000,
    6: 1_000_000,
    7: 4_000_000,
}
DEFAULT_LEVEL = 4


class GameError(RuntimeError):
    """The caller asked for something this game cannot do."""


@dataclass
class Clock:
    """A per-side clock, in milliseconds.

    Optional: a session with no clock plays every move at the level's node cap
    and nobody can lose on time. With one, the engine is told the real clock
    and its own time management decides what to spend.
    """

    initial_ms: int
    increment_ms: int = 0
    remaining: dict[str, int] = field(default_factory=dict)

    def __post_init__(self) -> None:
        if not self.remaining:
            self.remaining = {"white": self.initial_ms, "black": self.initial_ms}

    def charge(self, color: Color, elapsed_ms: int) -> bool:
        """Deduct a move's time. Returns False when the side has flagged."""
        self.remaining[color] -= elapsed_ms
        if self.remaining[color] <= 0:
            self.remaining[color] = 0
            return False
        self.remaining[color] += self.increment_ms
        return True

    def as_dict(self) -> dict:
        return {
            "initialMs": self.initial_ms,
            "incrementMs": self.increment_ms,
            "whiteMs": self.remaining["white"],
            "blackMs": self.remaining["black"],
        }


@dataclass
class PlayedMove:
    uci: str
    san: str
    by: str  # "human" or an engine name
    score_cp: int | None = None
    mate: int | None = None
    depth: int = 0
    time_ms: int = 0

    def as_dict(self) -> dict:
        return {
            "uci": self.uci,
            "san": self.san,
            "by": self.by,
            "scoreCp": self.score_cp,
            "mate": self.mate,
            "depth": self.depth,
            "timeMs": self.time_ms,
        }


class Subscriber:
    """One WebSocket's view of a session.

    The queue is bounded and drops its oldest entry when full. `info` lines
    arrive several times a second per side and a slow client must not be able
    to make the server hold them all -- the newest search line is the only one
    worth anything anyway, and the events that matter (a move, the end of the
    game) are rare enough never to be the ones dropped in practice.
    """

    def __init__(self, maxsize: int = 256) -> None:
        self.queue: asyncio.Queue[dict] = asyncio.Queue(maxsize=maxsize)
        self.dropped = 0

    def put(self, event: dict) -> None:
        try:
            self.queue.put_nowait(event)
        except asyncio.QueueFull:
            with contextlib.suppress(asyncio.QueueEmpty):
                self.queue.get_nowait()
                self.dropped += 1
            with contextlib.suppress(asyncio.QueueFull):
                self.queue.put_nowait(event)


class GameSession:
    def __init__(
        self,
        pool: EnginePool,
        *,
        mode: Mode = "play",
        human_color: Color | None = "white",
        level: int = DEFAULT_LEVEL,
        clock: Clock | None = None,
        start_fen: str | None = None,
        settings: Settings | None = None,
    ) -> None:
        self.id = uuid.uuid4().hex[:12]
        self.pool = pool
        self.settings = settings or default_settings
        self.mode: Mode = mode
        self.human_color: Color | None = human_color if mode == "play" else None
        self.level = level if level in LEVELS else DEFAULT_LEVEL
        self.clock = clock
        self.start_fen = start_fen or "startpos"

        self.created_at = datetime.now(timezone.utc)
        self.finished_at: datetime | None = None

        self.moves: list[str] = []
        self.history: list[PlayedMove] = []
        self.status: Status | None = None
        self.legal: list[LegalMove] = []
        self.result = "*"
        self.termination = ""
        self.last_info: dict[str, dict] = {}

        self.engine_name = "Horizon"
        self.stored_game_id: int | None = None

        # Called once, when the game stops being in progress. The session
        # knows nothing about the database; the manager that owns it does.
        self.on_finish: Callable[["GameSession"], Awaitable[None]] | None = None

        self._subscribers: set[Subscriber] = set()
        self._lock = asyncio.Lock()
        self._engine_task: asyncio.Task | None = None
        self._searching: Engine | None = None
        self._turn_started = time.monotonic()
        self._closed = False

    # -- identity ----------------------------------------------------------
    @property
    def white(self) -> str:
        if self.mode == "watch":
            return self.engine_name
        return "You" if self.human_color == "white" else self.engine_name

    @property
    def black(self) -> str:
        if self.mode == "watch":
            return self.engine_name
        return "You" if self.human_color == "black" else self.engine_name

    def engine_key(self, color: Color) -> str:
        # One process per side in a watch game, so each keeps its own
        # transposition table and the two are really playing each other.
        return f"{self.id}:{color}" if self.mode == "watch" else self.id

    @property
    def side_to_move(self) -> Color:
        return "white" if self.status is None else self.status.side_to_move  # type: ignore[return-value]

    @property
    def over(self) -> bool:
        return self.result != "*"

    @property
    def engine_to_move(self) -> bool:
        if self.over:
            return False
        return self.mode == "watch" or self.side_to_move != self.human_color

    # -- lifecycle ---------------------------------------------------------
    async def start(self) -> None:
        await self.refresh()

        # The engine refuses a FEN it considers illegal -- a side not to move
        # standing in check, say -- and carries on with the position it had.
        # That is the right thing for it to do and the wrong thing for us to
        # ignore: a game would silently start from somewhere else. There is
        # no way to ask the engine "is this legal?" other than to set it and
        # look, which is the point (D5).
        #
        # Only the placement and the side to move are compared. The engine
        # normalises the rest -- most visibly the en passant square, which it
        # records only when a capture is actually available (D17) -- so a FEN
        # it accepted does not always come back spelled the way it went in.
        # The failure being caught is "the FEN was rejected and we are on a
        # different board", and that always differs in the placement.
        if self.start_fen != "startpos" and self.status is not None:
            if self.status.fen.split()[:2] != self.start_fen.split()[:2]:
                raise GameError(f"the engine would not accept that position: {self.start_fen}")

        self.maybe_start_engine()

    async def close(self) -> None:
        self._closed = True
        await self._cancel_engine()
        keys = (
            [self.engine_key("white"), self.engine_key("black")]
            if self.mode == "watch"
            else [self.engine_key("white")]
        )
        for key in keys:
            await self.pool.release(key)
        self.broadcast({"type": "closed"})

    async def _cancel_engine(self) -> None:
        task, self._engine_task = self._engine_task, None
        if task is None or task.done():
            return
        # Tell the engine to stop before cancelling the task waiting on it.
        # Cancelling alone leaves a search running and an unread `bestmove` in
        # the pipe, which the next command's reply then arrives behind -- the
        # off-by-one-answer failure that D23 is about, reached from the other
        # direction.
        if self._searching is not None:
            self._searching.stop()
        task.cancel()
        with contextlib.suppress(asyncio.CancelledError, Exception):
            await task

    # -- state -------------------------------------------------------------
    async def _engine(self, color: Color) -> Engine:
        key = self.engine_key(color)
        engine = await self.pool.acquire(key, {"Hash": self.settings.max_hash_mb})
        self.pool.touch(key)
        return engine

    async def refresh(self) -> None:
        """Ask the engine where we are and what can be played from here."""
        engine = await self._engine(self.side_to_move if self.status else "white")
        self.status = await engine.status(self.start_fen, self.moves)
        self.legal = await engine.legal_moves(self.start_fen, self.moves)
        self._settle_result()

    def _settle_result(self) -> None:
        if self.status is None or self.over:
            return

        outcome = self.status.result
        if outcome == "none":
            return

        if outcome == "checkmate":
            # The side to move has no moves and is in check, so it lost.
            self._finish("0-1" if self.status.side_to_move == "white" else "1-0", outcome)
        else:
            self._finish("1/2-1/2", outcome)

    def _finish(self, result: str, termination: str) -> None:
        if self.over:
            return
        self.result = result
        self.termination = termination
        self.finished_at = datetime.now(timezone.utc)
        if self.on_finish is not None:
            asyncio.create_task(self.on_finish(self))

    # -- moves -------------------------------------------------------------
    def find_legal(self, uci: str) -> LegalMove | None:
        for move in self.legal:
            if move.uci == uci:
                return move

        # A promotion sent without its piece is the commonest thing a board UI
        # gets wrong, and defaulting to a queen is wrong often enough to be
        # worth refusing rather than guessing.
        return None

    async def play_human(self, uci: str) -> PlayedMove:
        async with self._lock:
            if self.over:
                raise GameError("the game is over")
            if self.mode != "play" or self.side_to_move != self.human_color:
                raise GameError("not your move")

            move = self.find_legal(uci)
            if move is None:
                raise GameError(f"{uci} is not legal here")

            elapsed_ms = int((time.monotonic() - self._turn_started) * 1000)
            if self.clock is not None and not self.clock.charge(self.human_color, elapsed_ms):
                self._finish("0-1" if self.human_color == "white" else "1-0", "time")
                self.broadcast(self.state_event())
                return PlayedMove(uci=uci, san="", by="human", time_ms=elapsed_ms)

            played = PlayedMove(uci=move.uci, san=move.san, by="human", time_ms=elapsed_ms)
            await self._apply(played)

        self.maybe_start_engine()
        return played

    async def abandon(self) -> None:
        """End a game nobody is watching any more. Result stays `*`."""
        async with self._lock:
            self._finish("*", "abandoned")
        await self._cancel_engine()

    async def resign(self) -> None:
        async with self._lock:
            if self.over or self.human_color is None:
                return
            self._finish("0-1" if self.human_color == "white" else "1-0", "resigned")
        await self._cancel_engine()
        self.broadcast(self.state_event())

    async def _apply(self, played: PlayedMove) -> None:
        self.moves.append(played.uci)
        self.history.append(played)
        await self.refresh()
        self._turn_started = time.monotonic()
        self.broadcast({"type": "move", "move": played.as_dict()})
        self.broadcast(self.state_event())

    # -- the engine's turn -------------------------------------------------
    def maybe_start_engine(self) -> None:
        if self._closed or not self.engine_to_move:
            return
        if self._engine_task is not None and not self._engine_task.done():
            return
        self._engine_task = asyncio.create_task(self._engine_turn())

    def limits_for(self, color: Color) -> Limits:
        nodes = LEVELS[self.level]
        if self.clock is None:
            return Limits(nodes=min(nodes, self.settings.max_nodes))

        return Limits(
            nodes=min(nodes, self.settings.max_nodes),
            wtime_ms=max(1, self.clock.remaining["white"]),
            btime_ms=max(1, self.clock.remaining["black"]),
            winc_ms=self.clock.increment_ms,
            binc_ms=self.clock.increment_ms,
        )

    async def _engine_turn(self) -> None:
        """Play engine moves until it is not the engine's turn any more.

        A watch game never hands over, so this loop is the whole game; a play
        game runs one iteration and stops.
        """
        try:
            while not self._closed and self.engine_to_move:
                color = self.side_to_move
                engine = await self._engine(color)
                limits = self.limits_for(color)

                def on_info(info: Info, side: Color = color) -> None:
                    payload = info.as_dict()
                    self.last_info[side] = payload
                    self.broadcast({"type": "info", "side": side, "info": payload})

                started = time.monotonic()
                budget = self.settings.max_movetime_ms / 1000 + self.settings.search_timeout_slack_s
                self._searching = engine
                try:
                    result = await engine.search(
                        limits,
                        fen=self.start_fen,
                        moves=self.moves,
                        on_info=on_info,
                        timeout=budget,
                    )
                finally:
                    self._searching = None
                elapsed_ms = int((time.monotonic() - started) * 1000)

                async with self._lock:
                    if self._closed or self.over:
                        return

                    if self.clock is not None and not self.clock.charge(color, elapsed_ms):
                        self._finish("0-1" if color == "white" else "1-0", "time")
                        self.broadcast(self.state_event())
                        return

                    move = self.find_legal(result.best)
                    if move is None:
                        # The engine is the rules authority, so a move it will
                        # not list as legal is a real bug and not something to
                        # paper over by picking another one.
                        self._finish(
                            "0-1" if color == "white" else "1-0",
                            f"illegal-move:{result.best}",
                        )
                        self.broadcast(
                            {"type": "error", "message": f"engine played an illegal move: {result.best}"}
                        )
                        self.broadcast(self.state_event())
                        return

                    await self._apply(
                        PlayedMove(
                            uci=move.uci,
                            san=move.san,
                            by=self.engine_name,
                            score_cp=result.info.score_cp,
                            mate=result.info.mate,
                            depth=result.info.depth,
                            time_ms=elapsed_ms,
                        )
                    )

        except asyncio.CancelledError:
            raise
        except EngineError as exc:
            self._finish("*", "engine-error")
            self.broadcast({"type": "error", "message": str(exc)})
        except Exception as exc:  # noqa: BLE001 - a session must not take the server with it
            self.broadcast({"type": "error", "message": f"{type(exc).__name__}: {exc}"})

    # -- events ------------------------------------------------------------
    def subscribe(self) -> Subscriber:
        sub = Subscriber()
        self._subscribers.add(sub)
        sub.put(self.state_event())
        for side, info in self.last_info.items():
            sub.put({"type": "info", "side": side, "info": info})
        return sub

    def unsubscribe(self, sub: Subscriber) -> None:
        self._subscribers.discard(sub)

    def broadcast(self, event: dict) -> None:
        for sub in list(self._subscribers):
            sub.put(event)

    # -- serialisation -----------------------------------------------------
    def state_event(self) -> dict:
        return {"type": "state", "game": self.as_dict()}

    def as_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "mode": self.mode,
            "humanColor": self.human_color,
            "level": self.level,
            "nodes": LEVELS[self.level],
            "white": self.white,
            "black": self.black,
            "engineName": self.engine_name,
            "startFen": self.start_fen,
            "fen": self.status.fen if self.status else "",
            "sideToMove": self.side_to_move,
            "check": bool(self.status and self.status.check),
            "moves": list(self.moves),
            "san": [m.san for m in self.history],
            "history": [m.as_dict() for m in self.history],
            "legal": [{"uci": m.uci, "san": m.san} for m in self.legal],
            "result": self.result,
            "termination": self.termination,
            "over": self.over,
            "clock": self.clock.as_dict() if self.clock else None,
            "engineToMove": self.engine_to_move,
            "storedGameId": self.stored_game_id,
        }

    def to_pgn(self) -> str:
        return pgn.build(
            white=self.white,
            black=self.black,
            result=self.result,
            san=[m.san for m in self.history],
            start_fen=self.start_fen,
            termination=self.termination,
            date=self.created_at,
            extra={"Level": str(self.level), "Nodes": str(LEVELS[self.level])},
        )
