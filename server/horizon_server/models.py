"""Database models.

One table for now, because one thing writes to the database: finished games.
The harness's job store (`testing/store.py`) keeps its own tests, workers and
pair log, and the Tests page in M14 reads it there rather than through a copy
kept in step by hand.

The lesson being applied is the harness's own: `store.py` declared a `games`
table at M6 and nothing wrote to it, so by M7 nobody could say whether the
schema was right. A table that nothing writes is a guess with a `CREATE`
statement in front of it.
"""

from __future__ import annotations

from datetime import datetime, timezone

from sqlalchemy import JSON, DateTime, Integer, String, Text
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column


def utcnow() -> datetime:
    return datetime.now(timezone.utc)


class Base(DeclarativeBase):
    pass


class Game(Base):
    """A finished game, stored whole.

    Both the move list and the PGN are kept. The move list is what replays the
    game -- the engine is the only thing that can turn it back into positions,
    and it wants UCI -- while the PGN is what a human downloads and what every
    other chess tool reads. Deriving either from the other at read time would
    mean a rules implementation in the reader (D5).
    """

    __tablename__ = "games"

    id: Mapped[int] = mapped_column(Integer, primary_key=True, autoincrement=True)

    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), default=utcnow)
    finished_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)

    # play = a human against an engine, watch = engine against engine.
    source: Mapped[str] = mapped_column(String(16), default="play")

    white: Mapped[str] = mapped_column(String(64), default="?")
    black: Mapped[str] = mapped_column(String(64), default="?")

    start_fen: Mapped[str] = mapped_column(Text, default="startpos")
    moves: Mapped[str] = mapped_column(Text, default="")  # UCI, space separated
    san: Mapped[str] = mapped_column(Text, default="")  # SAN, space separated
    pgn: Mapped[str] = mapped_column(Text, default="")

    ply_count: Mapped[int] = mapped_column(Integer, default=0)

    # "1-0" | "0-1" | "1/2-1/2" | "*" while unfinished.
    result: Mapped[str] = mapped_column(String(8), default="*")
    # The engine's own word for how it ended: checkmate, stalemate,
    # draw-fifty, draw-material, draw-repetition, resigned, abandoned.
    termination: Mapped[str] = mapped_column(String(32), default="")

    # Time control, level, engine options -- whatever the session was
    # configured with, so a game can be understood without the session.
    meta: Mapped[dict] = mapped_column(JSON, default=dict)

    def summary(self) -> dict:
        return {
            "id": self.id,
            "createdAt": self.created_at.isoformat() if self.created_at else None,
            "finishedAt": self.finished_at.isoformat() if self.finished_at else None,
            "source": self.source,
            "white": self.white,
            "black": self.black,
            "result": self.result,
            "termination": self.termination,
            "plyCount": self.ply_count,
        }

    def detail(self) -> dict:
        return {
            **self.summary(),
            "startFen": self.start_fen,
            "moves": self.moves.split() if self.moves else [],
            "san": self.san.split() if self.san else [],
            "pgn": self.pgn,
            "meta": self.meta or {},
        }
