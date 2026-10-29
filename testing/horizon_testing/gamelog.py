"""Every game of a match as JSON lines, written as each pair lands.

    header  {"type": "match", "a", "b", "go", "adjudicate", "started", ...}
    game    {"type": "game", "pair", "game", "white", "black", "opening",
             "moves", "fens", "scores", "mates", "depths", "ms", "result",
             "reason", "final_fen", "time"}
    end     {"type": "end", "summary", "time", ...}

One line per game, flushed at once, so the file can be followed while the
match runs (`testing/watch_match.py`) and replayed afterwards
(`testing/export_games.py`). `run_match.py` and `run_sprt.py` share it, so
the two cannot drift apart on the format.
"""

from __future__ import annotations

import json
import time
from pathlib import Path


class GameLog:
    def __init__(self, path: Path, name_a: str, name_b: str, **header) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        self._out = path.open("w", encoding="utf-8")
        self._names = {"A": name_a, "B": name_b}
        self._write({"type": "match", "a": name_a, "b": name_b, **header,
                     "started": time.time()})

    def _write(self, row: dict) -> None:
        self._out.write(json.dumps(row) + "\n")
        self._out.flush()

    def on_games(self, index: int, pair) -> None:
        """`run_pairs`'s `on_games` hook."""
        for game, record in enumerate(pair.records):
            self._write({
                "type": "game",
                "pair": index,
                "game": game,
                "white": self._names[record.white],
                "black": self._names[record.black],
                "opening": record.opening,
                "moves": [p.move for p in record.plies],
                "fens": [p.fen for p in record.plies],
                "scores": [p.score for p in record.plies],
                "mates": [p.mate for p in record.plies],
                "depths": [p.depth for p in record.plies],
                "ms": [p.ms for p in record.plies],
                "result": record.result,
                "reason": record.reason,
                "final_fen": record.final_fen,
                "time": time.time(),
            })

    def close(self, summary: str, **extra) -> None:
        self._write({"type": "end", "summary": summary, **extra, "time": time.time()})
        self._out.close()
