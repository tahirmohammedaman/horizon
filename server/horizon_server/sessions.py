"""The registry of live sessions, and what happens to a game when it ends.

Sessions live in memory; games live in the database. The split is deliberate:
a session is a process, a lock and a set of sockets, none of which survive a
restart and none of which are worth persisting. A finished game is a record.
"""

from __future__ import annotations

import asyncio
import contextlib
import time

from sqlalchemy import select

from .config import Settings, settings as default_settings
from .db import Database
from .game import LEVELS, Clock, GameSession, Mode
from .models import Game
from .pool import EnginePool


class SessionManager:
    def __init__(self, pool: EnginePool, database: Database, settings: Settings | None = None) -> None:
        self.pool = pool
        self.db = database
        self.settings = settings or default_settings
        self.sessions: dict[str, GameSession] = {}
        self._last_seen: dict[str, float] = {}
        self._reaper: asyncio.Task | None = None

    async def start(self) -> None:
        if self._reaper is None:
            self._reaper = asyncio.create_task(self._reap_forever())

    async def close(self) -> None:
        if self._reaper is not None:
            self._reaper.cancel()
            with contextlib.suppress(asyncio.CancelledError):
                await self._reaper
            self._reaper = None

        for session in list(self.sessions.values()):
            with contextlib.suppress(Exception):
                await session.close()
        self.sessions.clear()

    # -- creation ----------------------------------------------------------
    async def create(
        self,
        *,
        mode: Mode = "play",
        color: str = "white",
        level: int = 4,
        clock: Clock | None = None,
        start_fen: str | None = None,
    ) -> GameSession:
        session = GameSession(
            self.pool,
            mode=mode,
            human_color="black" if color == "black" else "white",
            level=level,
            clock=clock,
            start_fen=start_fen,
            settings=self.settings,
        )
        session.on_finish = self.persist

        self.sessions[session.id] = session
        self._last_seen[session.id] = time.monotonic()

        try:
            await session.start()
        except Exception:
            # A session that could not start must not be left in the registry
            # holding an engine lease nobody will ever release.
            await self.remove(session.id)
            raise

        return session

    def get(self, session_id: str) -> GameSession | None:
        session = self.sessions.get(session_id)
        if session is not None:
            self._last_seen[session_id] = time.monotonic()
        return session

    async def remove(self, session_id: str) -> None:
        session = self.sessions.pop(session_id, None)
        self._last_seen.pop(session_id, None)
        if session is not None:
            await session.close()

    # -- persistence -------------------------------------------------------
    async def persist(self, session: GameSession) -> int | None:
        """Write a finished game. Called once, by the session that ended.

        An abandoned game -- result still `*` because the engine died or the
        session was reaped mid-move -- is stored too. A game that ended badly
        is exactly the one worth having a record of.
        """
        if not session.history:
            return None

        game = Game(
            created_at=session.created_at,
            finished_at=session.finished_at,
            source=session.mode,
            white=session.white,
            black=session.black,
            start_fen=session.start_fen,
            moves=" ".join(session.moves),
            san=" ".join(m.san for m in session.history),
            pgn=session.to_pgn(),
            ply_count=len(session.moves),
            result=session.result,
            termination=session.termination,
            meta={
                "level": session.level,
                "nodes": LEVELS[session.level],
                "clock": session.clock.as_dict() if session.clock else None,
                "engine": session.engine_name,
            },
        )

        async with self.db.session() as db:
            db.add(game)
            await db.commit()
            await db.refresh(game)

        session.stored_game_id = game.id
        session.broadcast(session.state_event())
        return game.id

    async def games(self, limit: int = 50, offset: int = 0, source: str | None = None) -> list[Game]:
        query = select(Game).order_by(Game.id.desc()).limit(limit).offset(offset)
        if source:
            query = query.where(Game.source == source)
        async with self.db.session() as db:
            return list((await db.execute(query)).scalars())

    async def game(self, game_id: int) -> Game | None:
        async with self.db.session() as db:
            return await db.get(Game, game_id)

    # -- reaping -----------------------------------------------------------
    async def _reap_forever(self) -> None:
        interval = max(5, self.settings.session_idle_seconds // 4)
        while True:
            await asyncio.sleep(interval)
            await self.reap()

    async def reap(self) -> int:
        """Close sessions nobody has touched lately.

        A browser tab that goes away takes its WebSocket with it but not its
        session, and a watch session left alone plays chess forever at the
        server's expense.
        """
        cutoff = time.monotonic() - self.settings.session_idle_seconds
        stale = [sid for sid, seen in self._last_seen.items() if seen < cutoff]
        for sid in stale:
            session = self.sessions.get(sid)
            if session is not None and not session.over:
                await session.abandon()
            await self.remove(sid)
        return len(stale)

    def touch(self, session_id: str) -> None:
        if session_id in self.sessions:
            self._last_seen[session_id] = time.monotonic()
