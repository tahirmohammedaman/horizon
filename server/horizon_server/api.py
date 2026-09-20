"""REST and WebSocket routes.

The REST side creates and inspects; the WebSocket side is where a game
actually happens, because a search produces `info` lines for as long as it
runs and polling for them would be both slower and worse.

Nothing here decides a rule. A move posted by a client is checked against the
legal list the engine produced, and the reason a game is over is the word the
engine used for it.
"""

from __future__ import annotations

import asyncio
import contextlib

from fastapi import APIRouter, HTTPException, Query, Request, WebSocket, WebSocketDisconnect
from fastapi.responses import PlainTextResponse
from pydantic import BaseModel, Field

from .game import LEVELS, Clock, GameError, GameSession
from .pool import PoolExhausted
from .sessions import SessionManager

router = APIRouter(prefix="/api")


def manager(request: Request) -> SessionManager:
    return request.app.state.sessions


def require(sessions: SessionManager, session_id: str) -> GameSession:
    session = sessions.get(session_id)
    if session is None:
        raise HTTPException(status_code=404, detail="no such session")
    return session


# ---------------------------------------------------------------------------
# Requests
# ---------------------------------------------------------------------------


class NewGame(BaseModel):
    mode: str = Field(default="play", pattern="^(play|watch)$")
    color: str = Field(default="white", pattern="^(white|black|random)$")
    level: int = Field(default=4, ge=1, le=max(LEVELS))

    # Both in milliseconds; omit for an untimed game at the level's node cap.
    initial_ms: int | None = Field(default=None, ge=1_000, le=3_600_000, alias="initialMs")
    increment_ms: int = Field(default=0, ge=0, le=60_000, alias="incrementMs")

    start_fen: str | None = Field(default=None, alias="startFen")

    model_config = {"populate_by_name": True}


class MoveRequest(BaseModel):
    uci: str = Field(min_length=4, max_length=5)


# ---------------------------------------------------------------------------
# Routes
# ---------------------------------------------------------------------------


@router.get("/health")
async def health(request: Request) -> dict:
    pool = request.app.state.pool
    return {
        "ok": True,
        "engine": pool.config.name,
        "engines": pool.size,
        "maxEngines": pool.settings.max_engines,
        "sessions": len(manager(request).sessions),
    }


@router.get("/engines")
async def engines(request: Request) -> dict:
    """What can be played against, and at what strengths.

    One engine for now. When HorizonNN arrives it is a second row here and a
    different `EvalMode` option on the same binary (D4), not a second server.
    """
    pool = request.app.state.pool
    return {
        "engines": [{"id": "classic", "name": pool.config.name, "eval": "Classic"}],
        "levels": [{"level": level, "nodes": nodes} for level, nodes in sorted(LEVELS.items())],
    }


@router.post("/games", status_code=201)
async def create_game(body: NewGame, request: Request) -> dict:
    import random

    sessions = manager(request)
    color = body.color if body.color != "random" else random.choice(("white", "black"))

    clock = (
        Clock(initial_ms=body.initial_ms, increment_ms=body.increment_ms)
        if body.initial_ms is not None
        else None
    )

    try:
        session = await sessions.create(
            mode=body.mode,  # type: ignore[arg-type]
            color=color,
            level=body.level,
            clock=clock,
            start_fen=body.start_fen,
        )
    except GameError as exc:
        raise HTTPException(status_code=400, detail=str(exc)) from exc
    except PoolExhausted as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    except Exception as exc:  # noqa: BLE001 - the engine failing to start is a 502, not a 500
        raise HTTPException(status_code=502, detail=f"could not start an engine: {exc}") from exc

    return session.as_dict()


@router.get("/games/{session_id}")
async def get_game(session_id: str, request: Request) -> dict:
    return require(manager(request), session_id).as_dict()


@router.post("/games/{session_id}/moves")
async def post_move(session_id: str, body: MoveRequest, request: Request) -> dict:
    session = require(manager(request), session_id)
    try:
        await session.play_human(body.uci)
    except GameError as exc:
        raise HTTPException(status_code=409, detail=str(exc)) from exc
    return session.as_dict()


@router.post("/games/{session_id}/resign")
async def post_resign(session_id: str, request: Request) -> dict:
    session = require(manager(request), session_id)
    await session.resign()
    return session.as_dict()


@router.delete("/games/{session_id}", status_code=204)
async def delete_game(session_id: str, request: Request) -> None:
    await manager(request).remove(session_id)


@router.get("/games/{session_id}/pgn", response_class=PlainTextResponse)
async def get_session_pgn(session_id: str, request: Request) -> str:
    return require(manager(request), session_id).to_pgn()


# -- stored games -----------------------------------------------------------


@router.get("/archive")
async def archive(
    request: Request,
    limit: int = Query(default=50, ge=1, le=200),
    offset: int = Query(default=0, ge=0),
    source: str | None = Query(default=None, pattern="^(play|watch)$"),
) -> dict:
    games = await manager(request).games(limit=limit, offset=offset, source=source)
    return {"games": [g.summary() for g in games]}


@router.get("/archive/{game_id}")
async def archived_game(game_id: int, request: Request) -> dict:
    game = await manager(request).game(game_id)
    if game is None:
        raise HTTPException(status_code=404, detail="no such game")
    return game.detail()


@router.get("/archive/{game_id}/pgn", response_class=PlainTextResponse)
async def archived_pgn(game_id: int, request: Request) -> str:
    game = await manager(request).game(game_id)
    if game is None:
        raise HTTPException(status_code=404, detail="no such game")
    return game.pgn


# ---------------------------------------------------------------------------
# WebSocket
# ---------------------------------------------------------------------------


@router.websocket("/games/{session_id}/ws")
async def game_socket(websocket: WebSocket, session_id: str) -> None:
    sessions: SessionManager = websocket.app.state.sessions
    session = sessions.get(session_id)

    await websocket.accept()
    if session is None:
        await websocket.send_json({"type": "error", "message": "no such session"})
        await websocket.close()
        return

    subscriber = session.subscribe()
    pump = asyncio.create_task(_pump(websocket, subscriber.queue))

    try:
        while True:
            message = await websocket.receive_json()
            sessions.touch(session_id)
            await _handle(session, message, websocket)
    except WebSocketDisconnect:
        pass
    except (ValueError, TypeError, RuntimeError):
        # A client sending something that is not JSON is a client problem.
        pass
    finally:
        session.unsubscribe(subscriber)
        pump.cancel()
        with contextlib.suppress(asyncio.CancelledError):
            await pump


async def _pump(websocket: WebSocket, queue: asyncio.Queue[dict]) -> None:
    """Forward session events to the socket until one of them goes away."""
    try:
        while True:
            event = await queue.get()
            await websocket.send_json(event)
    except (WebSocketDisconnect, RuntimeError):
        pass


async def _handle(session: GameSession, message: dict, websocket: WebSocket) -> None:
    kind = message.get("type")

    if kind == "move":
        try:
            await session.play_human(str(message.get("uci", "")))
        except GameError as exc:
            await websocket.send_json({"type": "rejected", "message": str(exc)})
    elif kind == "resign":
        await session.resign()
    elif kind == "state":
        await websocket.send_json(session.state_event())
    elif kind == "ping":
        await websocket.send_json({"type": "pong"})
