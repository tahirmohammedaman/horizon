"""Server configuration, from the environment with sane local defaults.

Everything a public deployment must be able to clamp is here rather than
scattered through the request handlers: a hosted engine is free compute, and
the difference between a demo and a mining pool is whether the caps are real.
"""

from __future__ import annotations

import os
from dataclasses import dataclass, field
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


def _int(name: str, default: int) -> int:
    try:
        return int(os.environ[name])
    except (KeyError, ValueError):
        return default


def _path(name: str, default: Path) -> Path:
    raw = os.environ.get(name)
    return Path(raw).expanduser() if raw else default


@dataclass
class Settings:
    # -- engines -----------------------------------------------------------
    # One binary, the evaluation chosen by option (D4). Classic is all there
    # is until M11; the NN row appears when there is a net to point it at.
    engine_command: str = field(
        default_factory=lambda: os.environ.get(
            "HORIZON_ENGINE", str(REPO_ROOT / "build" / "Release" / "horizon")
        )
    )

    # -- caps --------------------------------------------------------------
    # A session keeps its engine process, and therefore its transposition
    # table, which is worth real playing strength. It also means a process per
    # session, so the pool is capped and idle ones are reaped.
    max_engines: int = field(default_factory=lambda: _int("HORIZON_MAX_ENGINES", 8))
    session_idle_seconds: int = field(default_factory=lambda: _int("HORIZON_SESSION_IDLE", 900))

    max_hash_mb: int = field(default_factory=lambda: _int("HORIZON_MAX_HASH", 64))
    max_threads: int = field(default_factory=lambda: _int("HORIZON_MAX_THREADS", 1))
    max_movetime_ms: int = field(default_factory=lambda: _int("HORIZON_MAX_MOVETIME", 10_000))
    max_nodes: int = field(default_factory=lambda: _int("HORIZON_MAX_NODES", 20_000_000))

    # A search that has not answered in this long has stopped respecting its
    # own limit; the driver sends `stop` and takes whatever it has.
    search_timeout_slack_s: float = 30.0

    # -- storage -----------------------------------------------------------
    # sqlite locally, Postgres when a DSN says so (D25). The SQL is ordinary
    # and the swap is a driver change.
    database_url: str = field(
        default_factory=lambda: os.environ.get(
            "HORIZON_DATABASE_URL",
            f"sqlite+aiosqlite:///{REPO_ROOT / 'server' / 'horizon.db'}",
        )
    )

    # -- web ---------------------------------------------------------------
    cors_origins: tuple[str, ...] = field(
        default_factory=lambda: tuple(
            o.strip()
            for o in os.environ.get(
                "HORIZON_CORS_ORIGINS", "http://localhost:5173,http://127.0.0.1:5173"
            ).split(",")
            if o.strip()
        )
    )

    # Where `npm run build` puts the frontend. Served directly when it exists,
    # so a deployment is one process rather than two.
    web_dist: Path = field(default_factory=lambda: _path("HORIZON_WEB_DIST", REPO_ROOT / "web" / "dist"))

    @property
    def is_sqlite(self) -> bool:
        return self.database_url.startswith("sqlite")


settings = Settings()
