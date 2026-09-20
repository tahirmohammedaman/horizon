"""Shared fixtures.

Every test here drives a **real engine process**. Mocking it would test the
mock: the whole claim the backend makes is that it asks the engine rather than
deciding anything itself, and a fake engine cannot falsify that claim.
"""

from __future__ import annotations

import os
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
ENGINE = Path(os.environ.get("HORIZON_ENGINE", REPO_ROOT / "build" / "Release" / "horizon"))

requires_engine = pytest.mark.skipif(
    not ENGINE.is_file(), reason=f"no engine binary at {ENGINE}; build one first"
)


@pytest.fixture
def engine_path() -> str:
    return str(ENGINE)


@pytest.fixture
def settings(tmp_path):
    from horizon_server.config import Settings

    return Settings(
        engine_command=str(ENGINE),
        max_engines=4,
        session_idle_seconds=60,
        database_url=f"sqlite+aiosqlite:///{tmp_path / 'test.db'}",
        web_dist=tmp_path / "no-frontend-here",
    )
