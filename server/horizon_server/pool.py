"""The engine process pool, with session affinity.

Two things this has to get right.

**Affinity.** A session keeps the same process for its whole game, because the
process owns the transposition table and a warm table is worth real strength.
Handing a session a fresh engine every move would make the hosted engine
measurably weaker than the same binary run locally, for no reason a user could
see.

**Caps.** A public engine is free compute. The pool is bounded, idle leases are
reaped, and every option that costs memory or cores is clamped on the way in
rather than trusted from the request.
"""

from __future__ import annotations

import asyncio
import time
from dataclasses import dataclass

from .config import Settings, settings as default_settings
from .uci import Engine, EngineConfig, EngineDied, EngineError


class PoolExhausted(RuntimeError):
    """Every engine slot is leased. The caller should retry or be turned away."""


@dataclass
class Lease:
    engine: Engine
    key: str
    last_used: float


class EnginePool:
    """Leases engine processes to sessions, keyed by whatever the caller calls
    a session.

    A key is a session id for a game and something like `watch:12:white` for
    one side of a spectated game -- the pool does not care, it only promises
    that the same key gets the same process until it is released or reaped.
    """

    def __init__(self, config: EngineConfig, settings: Settings | None = None) -> None:
        self.config = config
        self.settings = settings or default_settings
        self._leases: dict[str, Lease] = {}
        self._lock = asyncio.Lock()
        self._reaper: asyncio.Task | None = None

    # -- lifecycle ---------------------------------------------------------
    async def start(self) -> None:
        if self._reaper is None:
            self._reaper = asyncio.create_task(self._reap_forever())

    async def close(self) -> None:
        if self._reaper is not None:
            self._reaper.cancel()
            try:
                await self._reaper
            except asyncio.CancelledError:
                pass
            self._reaper = None

        async with self._lock:
            engines = [lease.engine for lease in self._leases.values()]
            self._leases.clear()
        await asyncio.gather(*(e.quit() for e in engines), return_exceptions=True)

    # -- leasing -----------------------------------------------------------
    async def acquire(self, key: str, options: dict[str, str | int] | None = None) -> Engine:
        """The engine for `key`, started if it does not exist yet.

        A dead process -- crashed, or reaped between calls -- is replaced
        rather than reported: a crash is a bug worth finding, but a user in
        the middle of a game is not the right place to surface it, and the
        game's own move history is enough to carry on from.
        """
        async with self._lock:
            lease = self._leases.get(key)
            if lease is not None and lease.engine.alive:
                lease.last_used = time.monotonic()
                return lease.engine

            if lease is not None:
                self._leases.pop(key, None)
                asyncio.create_task(_quietly_quit(lease.engine))

            if len(self._leases) >= self.settings.max_engines:
                if not await self._evict_idle_locked():
                    raise PoolExhausted(
                        f"all {self.settings.max_engines} engine slots are in use"
                    )

            engine = await Engine.start(self.config)
            self._leases[key] = Lease(engine=engine, key=key, last_used=time.monotonic())

        for name, value in (options or {}).items():
            await engine.set_option(name, self.clamp_option(name, value))

        return engine

    async def release(self, key: str) -> None:
        async with self._lock:
            lease = self._leases.pop(key, None)
        if lease is not None:
            await _quietly_quit(lease.engine)

    def touch(self, key: str) -> None:
        lease = self._leases.get(key)
        if lease is not None:
            lease.last_used = time.monotonic()

    @property
    def size(self) -> int:
        return len(self._leases)

    # -- caps --------------------------------------------------------------
    def clamp_option(self, name: str, value: str | int) -> str | int:
        caps = {"Hash": self.settings.max_hash_mb, "Threads": self.settings.max_threads}
        if name in caps:
            try:
                return max(1, min(int(value), caps[name]))
            except (TypeError, ValueError):
                return caps[name]
        return value

    # -- reaping -----------------------------------------------------------
    async def _evict_idle_locked(self) -> bool:
        """Drop the least recently used lease. Caller holds the lock."""
        if not self._leases:
            return False
        oldest = min(self._leases.values(), key=lambda lease: lease.last_used)
        self._leases.pop(oldest.key, None)
        asyncio.create_task(_quietly_quit(oldest.engine))
        return True

    async def _reap_forever(self) -> None:
        interval = max(5, self.settings.session_idle_seconds // 4)
        while True:
            await asyncio.sleep(interval)
            await self.reap()

    async def reap(self) -> int:
        """Quit engines nobody has used lately. Returns how many went."""
        cutoff = time.monotonic() - self.settings.session_idle_seconds
        async with self._lock:
            stale = [
                lease
                for lease in self._leases.values()
                if lease.last_used < cutoff or not lease.engine.alive
            ]
            for lease in stale:
                self._leases.pop(lease.key, None)

        await asyncio.gather(*(_quietly_quit(lease.engine) for lease in stale), return_exceptions=True)
        return len(stale)


async def _quietly_quit(engine: Engine) -> None:
    try:
        await engine.quit()
    except (EngineError, EngineDied):
        pass
