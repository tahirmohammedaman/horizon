"""The FastAPI application.

    horizon-server                      # uvicorn horizon_server.main:app
    HORIZON_ENGINE=/path/to/horizon horizon-server

The engine pool, the database and the session registry are started with the
app and stopped with it, so a reload leaves no orphaned engine processes --
which matters more than it sounds: an orphaned search is a core at 100% that
nothing is reading.
"""

from __future__ import annotations

import contextlib
from collections.abc import AsyncIterator
from pathlib import Path

from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse
from fastapi.staticfiles import StaticFiles

from .api import router
from .config import Settings, settings as default_settings
from .db import Database
from .pool import EnginePool
from .sessions import SessionManager
from .uci import EngineConfig


def create_app(settings: Settings | None = None) -> FastAPI:
    settings = settings or default_settings

    @contextlib.asynccontextmanager
    async def lifespan(app: FastAPI) -> AsyncIterator[None]:
        database = Database(settings)
        await database.connect()

        pool = EnginePool(
            EngineConfig(name="Horizon", command=settings.engine_command),
            settings=settings,
        )
        await pool.start()

        sessions = SessionManager(pool, database, settings)
        await sessions.start()

        app.state.settings = settings
        app.state.db = database
        app.state.pool = pool
        app.state.sessions = sessions

        try:
            yield
        finally:
            await sessions.close()
            await pool.close()
            await database.close()

    app = FastAPI(title="Horizon", version="0.1.0", lifespan=lifespan)

    if settings.cors_origins:
        app.add_middleware(
            CORSMiddleware,
            allow_origins=list(settings.cors_origins),
            allow_credentials=False,
            allow_methods=["*"],
            allow_headers=["*"],
        )

    app.include_router(router)
    _mount_frontend(app, settings.web_dist)
    return app


def _mount_frontend(app: FastAPI, dist: Path) -> None:
    """Serve the built frontend, when there is one.

    In development the Vite dev server serves it and talks to this one across
    CORS. In a deployment there is no dev server, so the API process serves
    the static build and the whole thing is one container.
    """
    if not dist.is_dir():
        return

    app.mount("/assets", StaticFiles(directory=dist / "assets"), name="assets")

    index = dist / "index.html"

    @app.get("/{path:path}", include_in_schema=False)
    async def spa(path: str) -> FileResponse:
        candidate = dist / path
        if path and candidate.is_file():
            return FileResponse(candidate)
        return FileResponse(index)


app = create_app()


def run() -> None:
    import uvicorn

    uvicorn.run(
        "horizon_server.main:app",
        host="0.0.0.0",  # noqa: S104 - behind nginx in a deployment
        port=8000,
        reload=False,
    )


if __name__ == "__main__":
    run()
