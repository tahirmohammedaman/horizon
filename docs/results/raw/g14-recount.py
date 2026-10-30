#!/usr/bin/env python3
"""G14: recount wins, draws and losses from archived games files.

    py -3.12 docs/results/raw/g14-recount.py FILE.jsonl[.gz] ...

Until G14, `run_match.py` / `run_sprt.py` / `anchor_rating.py` printed the
"+w =d -l" line from the pentanomial (`Pentanomial.trinomial`), which can't
tell a win-and-loss pair from a double draw and splits that bucket half and
half. The ledger copied that line. This counts the games themselves, from
A's side, in pairs where both games were played (the pairs the Elo uses),
next to the old recovered line. The Elo and the score never depended on it.
"""

from __future__ import annotations

import gzip
import json
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "testing"))
from horizon_testing import Pentanomial  # noqa: E402

for path in sys.argv[1:]:
    opener = gzip.open if path.endswith(".gz") else open
    a = None
    pairs: dict[int, list[float]] = defaultdict(list)
    with opener(path, "rt", encoding="utf-8") as f:
        for line in f:
            row = json.loads(line)
            if row["type"] == "match":
                a = row["a"]
            elif row["type"] == "game":
                if row["result"] == "1/2-1/2":
                    p = 0.5
                else:
                    p = 1.0 if (row["result"] == "1-0") == (row["white"] == a) else 0.0
                pairs[row["pair"]].append(p)
    played = [p for ps in pairs.values() if len(ps) == 2 for p in ps]
    penta = Pentanomial()
    for ps in pairs.values():
        if len(ps) == 2:
            penta.add(sum(ps))
    rw, rl, rd = penta.trinomial()
    print(f"{Path(path).name}: {a} {len(played)} games: played +{played.count(1.0)} "
          f"={played.count(0.5)} -{played.count(0.0)}   (old line +{rw} ={rd} -{rl}; "
          f"pentanomial {penta}; score {100 * penta.score:.1f}%)")
