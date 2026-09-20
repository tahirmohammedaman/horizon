"""Database setup: sqlite locally, Postgres when a DSN says so.

D25 put the harness's job store behind one module for exactly this reason --
the SQL is ordinary and the swap is a driver change. The same holds here, so
nothing below is dialect-specific: SQLAlchemy's async engine takes either URL
and the models use no Postgres-only types.
"""

from __future__ import annotations

from collections.abc import AsyncIterator
from contextlib import asynccontextmanager

from sqlalchemy.ext.asyncio import AsyncEngine, AsyncSession, async_sessionmaker, create_async_engine

from .config import Settings, settings as default_settings
from .models import Base


class Database:
    def __init__(self, settings: Settings | None = None) -> None:
        self.settings = settings or default_settings
        self.engine: AsyncEngine | None = None
        self._sessions: async_sessionmaker[AsyncSession] | None = None

    async def connect(self) -> None:
        url = self.settings.database_url

        # sqlite's default is one connection per pool checkout and a five
        # second lock timeout; a WebSocket server writes rarely and reads
        # often, so neither matters, but a file that does not exist yet does.
        self.engine = create_async_engine(url, echo=False, future=True)
        self._sessions = async_sessionmaker(self.engine, expire_on_commit=False)

        async with self.engine.begin() as conn:
            await conn.run_sync(Base.metadata.create_all)

    async def close(self) -> None:
        if self.engine is not None:
            await self.engine.dispose()
            self.engine = None
            self._sessions = None

    @asynccontextmanager
    async def session(self) -> AsyncIterator[AsyncSession]:
        if self._sessions is None:
            raise RuntimeError("database is not connected")
        async with self._sessions() as session:
            yield session
