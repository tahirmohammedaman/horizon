#!/usr/bin/env python3
"""Per-engine search statistics from match games files (G14).

    python3 docs/results/raw/g14-side-stats.py FILE.jsonl[.gz] ...

For each file and each engine: moves, mean depth reached, mean think time
(ms from `go` to `bestmove`, as the harness saw it), and how games ended.
At equal time this shows how deep each eval
gets; at equal depth, what each costs. The mover of a ply comes from its
FEN's side-to-move field, so it doesn't depend on the opening's length.
"""

from __future__ import annotations

import gzip
import json
import statistics
import sys
from collections import Counter, defaultdict


def rows(path: str):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8") as f:
        for line in f:
            row = json.loads(line)
            if row.get("type") == "game":
                yield row


def main() -> int:
    for path in sys.argv[1:]:
        depth: dict[str, list[int]] = defaultdict(list)
        ms: dict[str, list[int]] = defaultdict(list)
        plies: list[int] = []
        reasons: Counter = Counter()
        for g in rows(path):
            plies.append(len(g["moves"]))
            reasons[g["reason"]] += 1
            for fen, d, t in zip(g["fens"], g["depths"], g["ms"]):
                who = g["white"] if fen.split()[1] == "w" else g["black"]
                depth[who].append(d)
                ms[who].append(t)
        print(f"{path}: {len(plies)} games, {statistics.mean(plies):.1f} plies a game "
              f"(median {statistics.median(plies):.0f}); {dict(reasons.most_common())}")
        for who in sorted(depth):
            d, t = depth[who], ms[who]
            print(f"  {who:8s} {len(d):7d} moves  depth mean {statistics.mean(d):5.2f} "
                  f"median {statistics.median(d):4.1f}  think mean {statistics.mean(t):7.1f} ms "
                  f"median {statistics.median(t):6.1f} ms  total {sum(t) / 1000:8.1f} s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
