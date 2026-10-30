#!/usr/bin/env python3
"""Ratings on a public scale, from matches against Stockfish at a fixed UCI_Elo (D50).

    testing/anchor_rating.py data/g13-anchor/*.jsonl

Each file is one `run_match.py --games` match. Engine A is the engine being
rated; engine B is Stockfish limited to a strength, and its `--name-b` ends
in that UCI_Elo (`sf2800`). Per file: the Elo difference with its 95%
interval from the pentanomial (`sprt.py`), so the rating is the level plus
the difference. Per engine: the levels combined by inverse-variance weight.

The interval is statistical only. Stockfish's own calibration of UCI_Elo
(CCRL Blitz, fitted against the Stash engine, commit a08b8d4e) is good to
about +-100 Elo by its author's account, and that error is shared by every
number here. Read a rating as "about X on CCRL Blitz", never as X +- 30.
"""

from __future__ import annotations

import json
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing.sprt import Pentanomial  # noqa: E402


def level_of(name: str) -> int:
    found = re.search(r"(\d{4})$", name)
    if not found:
        raise SystemExit(f"cannot read a UCI_Elo from engine B's name {name!r}")
    return int(found.group(1))


def read(path: Path):
    header, games = None, []
    with path.open(encoding="utf-8") as f:
        for line in f:
            row = json.loads(line)
            if row["type"] == "match":
                header = row
            elif row["type"] == "game":
                games.append(row)
    return header, games


def main() -> int:
    per_engine = defaultdict(list)
    for path in map(Path, sys.argv[1:]):
        header, games = read(path)
        a, b = header["a"], header["b"]
        level = level_of(b)

        pairs, endings, ms = defaultdict(float), Counter(), defaultdict(list)
        complete = Counter()
        outcomes = defaultdict(list)
        for g in games:
            if g["result"] == "1/2-1/2":
                points = 0.5
            else:
                points = 1.0 if (g["result"] == "1-0") == (g["white"] == a) else 0.0
            pairs[g["pair"]] += points
            outcomes[g["pair"]].append(points)
            complete[g["pair"]] += 1
            endings[g["reason"]] += 1
            for i, t in enumerate(g.get("ms", [])):
                if t is not None:
                    white_moved = g["fens"][i].split()[1] == "w"
                    ms[g["white"] if white_moved else g["black"]].append(t)

        penta = Pentanomial()
        for pair, points in pairs.items():
            if complete[pair] == 2:
                penta.add(points)
        # Games as played, in the scored pairs (not the pentanomial's lossy
        # recovery, which reads a win-and-loss pair as two draws).
        played = [p for pair, ps in outcomes.items() if complete[pair] == 2 for p in ps]
        wins, losses, draws = played.count(1.0), played.count(0.0), played.count(0.5)
        elo = penta.elo()

        print(f"{path.name}: {a} vs {b} ({header.get('go')})")
        print(f"  {penta.games} games, +{wins} ={draws} -{losses}, {100 * penta.score:.1f}%")
        print(f"  endings {dict(endings)}")
        for name, times in ms.items():
            print(f"  {name}: {len(times)} moves, mean {sum(times) / len(times):.0f} ms")
        if elo is None or penta.score in (0.0, 1.0):
            print("  no finite Elo at this score: the level is too far away\n")
            continue
        rating = level + elo.estimate
        print(f"  {elo} vs {level} -> rating {rating:.0f} +- {elo.margin:.0f}\n")
        per_engine[a].append((rating, elo.margin, level, penta.games))

    for name, rows in per_engine.items():
        weights = [1 / (m / 1.96) ** 2 for _, m, _, _ in rows]
        mean = sum(w * r for w, (r, *_) in zip(weights, rows)) / sum(weights)
        margin = 1.96 / sum(weights) ** 0.5
        levels = ", ".join(f"{lv} ({n} games)" for _, _, lv, n in rows)
        print(f"{name}: about {mean:.0f} CCRL Blitz (statistical +- {margin:.0f}, "
              f"calibration +- ~100), from {levels}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
