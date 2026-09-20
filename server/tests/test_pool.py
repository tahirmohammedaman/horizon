"""The engine pool: affinity, caps, and reaping."""

from __future__ import annotations

import pytest
from conftest import requires_engine

from horizon_server.config import Settings
from horizon_server.pool import EnginePool, PoolExhausted
from horizon_server.uci import EngineConfig

pytestmark = requires_engine


@pytest.fixture
async def pool(engine_path):
    p = EnginePool(
        EngineConfig(name="Horizon", command=engine_path),
        settings=Settings(engine_command=engine_path, max_engines=2, session_idle_seconds=1),
    )
    await p.start()
    try:
        yield p
    finally:
        await p.close()


async def test_a_session_keeps_its_process(pool):
    # Affinity is not a nicety. The process owns the transposition table, and
    # handing a session a fresh one every move would make the hosted engine
    # weaker than the same binary run locally for no visible reason.
    first = await pool.acquire("session-a")
    second = await pool.acquire("session-a")
    assert first is second

    other = await pool.acquire("session-b")
    assert other is not first


async def test_the_pool_is_bounded(pool):
    await pool.acquire("a")
    await pool.acquire("b")
    assert pool.size == 2

    # A third lease evicts the least recently used rather than refusing, so a
    # new visitor is never turned away while an abandoned tab holds a slot.
    third = await pool.acquire("c")
    assert third.alive
    assert pool.size == 2


async def test_options_are_clamped_not_trusted(pool):
    assert pool.clamp_option("Hash", 100_000) == pool.settings.max_hash_mb
    assert pool.clamp_option("Threads", 64) == pool.settings.max_threads
    assert pool.clamp_option("Hash", 8) == 8
    assert pool.clamp_option("Hash", "nonsense") == pool.settings.max_hash_mb

    # An option with no cap passes through untouched.
    assert pool.clamp_option("EvalMode", "Classic") == "Classic"


async def test_a_dead_process_is_replaced(pool):
    engine = await pool.acquire("session")
    await engine.quit()
    assert not engine.alive

    replacement = await pool.acquire("session")
    assert replacement is not engine
    assert replacement.alive


async def test_reaping_closes_idle_engines(pool):
    import time

    await pool.acquire("stale")
    assert pool.size == 1

    # Reach past the clock rather than sleeping the test out.
    for lease in pool._leases.values():
        lease.last_used = time.monotonic() - 3600

    assert await pool.reap() == 1
    assert pool.size == 0


async def test_release_frees_the_slot(pool):
    await pool.acquire("a")
    await pool.release("a")
    assert pool.size == 0


async def test_a_full_pool_of_live_leases_is_reported(engine_path):
    """Eviction picks the least recently used, so exhaustion needs the
    pool to be unable to evict -- which only happens when it is empty."""
    p = EnginePool(
        EngineConfig(name="Horizon", command=engine_path),
        settings=Settings(engine_command=engine_path, max_engines=0),
    )
    try:
        with pytest.raises(PoolExhausted):
            await p.acquire("a")
    finally:
        await p.close()
