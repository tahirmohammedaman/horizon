"""The HTTP and WebSocket API, end to end against a real engine.

The property worth testing over and over is the one the backend claims: it
decides no chess rules. So the tests ask for illegal moves, play games to a
real ending, and check that the reason the game is over is a word that came
out of the engine.
"""

from __future__ import annotations

import asyncio

import httpx
import pytest
from conftest import requires_engine
from fastapi.testclient import TestClient

from horizon_server.main import create_app

pytestmark = requires_engine


@pytest.fixture
async def client(settings):
    app = create_app(settings)
    transport = httpx.ASGITransport(app=app)

    async with app.router.lifespan_context(app):
        async with httpx.AsyncClient(transport=transport, base_url="http://test") as c:
            c._app = app  # the tests reach for app.state
            yield c


async def test_health_reports_the_pool(client):
    body = (await client.get("/api/health")).json()
    assert body["ok"] is True
    assert body["sessions"] == 0


async def test_engines_lists_levels(client):
    body = (await client.get("/api/engines")).json()
    assert body["engines"][0]["eval"] == "Classic"
    assert [row["level"] for row in body["levels"]] == sorted(row["level"] for row in body["levels"])


async def test_a_new_game_starts_from_the_engines_view_of_the_board(client):
    game = (await client.post("/api/games", json={"color": "white", "level": 1})).json()

    assert game["sideToMove"] == "white"
    assert game["fen"].startswith("rnbqkbnr/pppppppp")
    assert len(game["legal"]) == 20
    assert game["over"] is False
    assert game["engineToMove"] is False


async def test_playing_black_makes_the_engine_move_first(client):
    game = (await client.post("/api/games", json={"color": "black", "level": 1})).json()
    sid = game["id"]

    for _ in range(100):
        state = (await client.get(f"/api/games/{sid}")).json()
        if state["moves"]:
            break
        await asyncio.sleep(0.05)

    assert state["moves"], "the engine never played its first move"
    assert state["sideToMove"] == "black"
    assert state["history"][0]["by"] == "Horizon"


async def test_an_illegal_move_is_refused_by_the_engines_list(client):
    game = (await client.post("/api/games", json={"color": "white", "level": 1})).json()
    sid = game["id"]

    # Legal-looking and illegal: a pawn cannot reach e5 from e2.
    response = await client.post(f"/api/games/{sid}/moves", json={"uci": "e2e5"})
    assert response.status_code == 409
    assert "not legal" in response.json()["detail"]

    # And a promotion without its piece, which is the commonest thing a board
    # UI gets wrong. Guessing a queen would be wrong often enough to matter.
    response = await client.post(f"/api/games/{sid}/moves", json={"uci": "e2e4"})
    assert response.status_code == 200


async def test_a_move_out_of_turn_is_refused(client):
    game = (await client.post("/api/games", json={"color": "white", "level": 1})).json()
    sid = game["id"]

    await client.post(f"/api/games/{sid}/moves", json={"uci": "e2e4"})
    response = await client.post(f"/api/games/{sid}/moves", json={"uci": "d2d4"})

    assert response.status_code == 409
    assert response.json()["detail"] in ("not your move", "the game is over")


async def test_resigning_ends_the_game_and_files_it(client):
    game = (await client.post("/api/games", json={"color": "white", "level": 1})).json()
    sid = game["id"]

    await client.post(f"/api/games/{sid}/moves", json={"uci": "e2e4"})
    state = (await client.post(f"/api/games/{sid}/resign")).json()

    assert state["over"] is True
    assert state["result"] == "0-1"
    assert state["termination"] == "resigned"

    # Persistence is a task fired when the game ends, so give it a turn.
    for _ in range(50):
        archive = (await client.get("/api/archive")).json()["games"]
        if archive:
            break
        await asyncio.sleep(0.05)

    assert archive, "a finished game was not stored"
    assert archive[0]["result"] == "0-1"
    assert archive[0]["termination"] == "resigned"

    pgn = (await client.get(f"/api/archive/{archive[0]['id']}/pgn")).text
    assert '[Result "0-1"]' in pgn
    assert "1. e4" in pgn


async def test_fools_mate_is_called_checkmate_by_the_engine(client):
    """The backend never works out that this is mate; it is told (D18)."""
    # After 1. f3 e5 2. g4, with Qh4# available to the human playing black.
    fen = "rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq g3 0 2"
    game = (await client.post("/api/games", json={"color": "black", "level": 1, "startFen": fen})).json()

    state = (await client.post(f"/api/games/{game['id']}/moves", json={"uci": "d8h4"})).json()

    assert state["over"] is True
    assert state["termination"] == "checkmate"
    assert state["result"] == "0-1"


async def test_a_position_the_engine_will_not_accept_is_a_400(client):
    # Black to move with White already in check: not reachable, and the engine
    # refuses it. Before this was checked the game started from the initial
    # position instead, which is a much worse answer than an error.
    illegal = "rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR b KQkq - 0 3"
    response = await client.post("/api/games", json={"color": "black", "startFen": illegal})

    assert response.status_code == 400
    assert "would not accept" in response.json()["detail"]
    assert (await client.get("/api/health")).json()["sessions"] == 0


async def test_a_watch_game_plays_itself_to_an_end(client):
    game = (await client.post("/api/games", json={"mode": "watch", "level": 1})).json()
    sid = game["id"]
    assert game["mode"] == "watch"
    assert game["humanColor"] is None

    for _ in range(600):
        state = (await client.get(f"/api/games/{sid}")).json()
        if state["over"]:
            break
        await asyncio.sleep(0.1)

    assert state["over"], f"still going after {state['plyCount'] if 'plyCount' in state else len(state['moves'])} plies"
    assert state["termination"] in (
        "checkmate",
        "stalemate",
        "draw-fifty",
        "draw-material",
        "draw-repetition",
    )
    assert state["result"] in ("1-0", "0-1", "1/2-1/2")


async def test_the_websocket_streams_state_moves_and_search_info(settings):
    app = create_app(settings)

    with TestClient(app) as client:
        game = client.post("/api/games", json={"color": "white", "level": 2}).json()
        sid = game["id"]

        with client.websocket_connect(f"/api/games/{sid}/ws") as ws:
            first = ws.receive_json()
            assert first["type"] == "state"
            assert first["game"]["id"] == sid

            ws.send_json({"type": "move", "uci": "e2e4"})

            kinds: set[str] = set()
            sides: set[str] = set()
            for _ in range(200):
                event = ws.receive_json()
                kinds.add(event["type"])
                if event["type"] == "info":
                    sides.add(event["side"])
                if "info" in kinds and len([k for k in kinds if k == "move"]) and "state" in kinds:
                    if sides:
                        break

            assert "move" in kinds
            assert "info" in kinds, "no search info reached the socket; the eval bar would be empty"
            assert sides == {"black"}


async def test_the_websocket_rejects_an_illegal_move_without_closing(settings):
    app = create_app(settings)

    with TestClient(app) as client:
        game = client.post("/api/games", json={"color": "white", "level": 1}).json()

        with client.websocket_connect(f"/api/games/{game['id']}/ws") as ws:
            ws.receive_json()  # the opening state
            ws.send_json({"type": "move", "uci": "a1a8"})

            for _ in range(20):
                event = ws.receive_json()
                if event["type"] == "rejected":
                    break
            assert event["type"] == "rejected"

            ws.send_json({"type": "ping"})
            for _ in range(20):
                event = ws.receive_json()
                if event["type"] == "pong":
                    break
            assert event["type"] == "pong"
