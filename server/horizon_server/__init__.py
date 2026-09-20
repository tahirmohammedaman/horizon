"""Horizon's backend: a FastAPI server that drives engine processes.

No chess rules live here. The engine is the single authority for legal moves,
terminal state and SAN (D5), and everything in this package asks it.
"""

__all__ = ["create_app"]


def __getattr__(name: str):  # pragma: no cover - import convenience
    if name == "create_app":
        from .main import create_app

        return create_app
    raise AttributeError(name)
