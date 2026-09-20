"""The async UCI driver, against a real engine."""

from __future__ import annotations

import asyncio

import pytest
from conftest import requires_engine

from horizon_server.uci import Engine, EngineConfig, Info, Limits, parse_info, parse_moves, parse_status

# asyncio_mode = "auto" in pyproject.toml runs the coroutine tests; the mark
# below is what skips all of them when there is no engine binary to drive.
pytestmark = requires_engine


@pytest.fixture
async def engine(engine_path):
    e = await Engine.start(EngineConfig(name="Horizon", command=engine_path))
    try:
        yield e
    finally:
        await e.quit()


# -- parsing, which needs no process -----------------------------------------


def test_parse_info_reads_every_field():
    info = parse_info(
        "info depth 12 seldepth 20 score cp -34 nodes 123456 nps 900000 "
        "hashfull 120 time 137 pv e2e4 e7e5 g1f3"
    )
    assert info == Info(
        depth=12,
        seldepth=20,
        score_cp=-34,
        mate=None,
        nodes=123456,
        nps=900000,
        hashfull=120,
        time_ms=137,
        pv=("e2e4", "e7e5", "g1f3"),
    )


def test_parse_info_distinguishes_mate_from_centipawns():
    assert parse_info("info depth 5 score mate 3 nodes 10").mate == 3
    assert parse_info("info depth 5 score mate 3 nodes 10").score_cp is None
    assert parse_info("info depth 5 score cp 3 nodes 10").score_cp == 3


def test_parse_info_ignores_the_free_text_channel():
    # `info string` is where the engine puts bench output and complaints. It
    # has no fields, and reading one out of it would be reading noise.
    assert parse_info("info string bench startpos bestmove e2e4 nodes 5") is None
    assert parse_info("bestmove e2e4") is None


def test_parse_status_keeps_the_fen_whole():
    line = (
        "status sidetomove black legal 20 check false result none "
        "fen rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
    )
    status = parse_status(line)
    assert status.side_to_move == "black"
    assert status.legal == 20
    assert status.check is False
    assert status.fen.endswith("w KQkq - 0 1")
    assert not status.over


def test_parse_moves_pairs_uci_with_san():
    moves = parse_moves("moves 2 e2e4:e4 e1g1:O-O")
    assert [(m.uci, m.san) for m in moves] == [("e2e4", "e4"), ("e1g1", "O-O")]


def test_limits_only_send_what_was_set():
    assert Limits(nodes=5000).to_command() == "go nodes 5000"
    assert Limits(wtime_ms=1000, binc_ms=100).to_command() == "go wtime 1000 binc 100"
    assert Limits().to_command() == "go depth 1"


# -- the process ------------------------------------------------------------


async def test_handshake_reports_the_engine_name(engine):
    assert engine.id_name.startswith("Horizon")
    assert "Hash" in engine.options_available
    assert engine.alive


async def test_status_comes_from_the_engine(engine):
    start = await engine.status()
    assert start.side_to_move == "white"
    assert start.legal == 20
    assert start.result == "none"

    # Fool's mate. The backend never works out that this is checkmate; it is
    # told (D18).
    mate = await engine.status(moves=["f2f3", "e7e5", "g2g4", "d8h4"])
    assert mate.result == "checkmate"
    assert mate.over
    assert mate.side_to_move == "white"


async def test_legal_moves_carry_san(engine):
    moves = await engine.legal_moves()
    assert len(moves) == 20
    assert {m.san for m in moves} >= {"e4", "Nf3", "a3"}

    castling = await engine.legal_moves(
        fen="r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
    )
    assert {"O-O", "O-O-O"} <= {m.san for m in castling}


async def test_search_returns_a_legal_move_and_streams_info(engine):
    seen: list[Info] = []
    result = await engine.search(Limits(nodes=20_000), on_info=seen.append)

    legal = {m.uci for m in await engine.legal_moves()}
    assert result.best in legal
    assert seen, "a search that reports no info lines has nothing to draw an eval bar from"
    assert max(i.depth for i in seen) >= 1


async def test_evaluate_is_symmetric_at_the_start(engine):
    # Not a claim about the evaluation -- a claim that we are reading it. The
    # start position is symmetric except for the tempo bonus, so the number
    # should be small and positive for the side to move either way.
    assert abs(await engine.evaluate()) < 100


async def test_stop_ends_an_infinite_search(engine):
    async def run():
        return await engine.search(Limits(infinite=True))

    task = asyncio.create_task(run())
    await asyncio.sleep(0.3)
    engine.stop()

    result = await asyncio.wait_for(task, timeout=10)
    assert result.best != "0000"


async def test_a_dead_engine_is_reported_as_dead(engine_path):
    e = await Engine.start(EngineConfig(name="Horizon", command=engine_path))
    await e.quit()
    assert not e.alive
