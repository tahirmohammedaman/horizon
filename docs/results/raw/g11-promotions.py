#!/usr/bin/env python3
"""Who promotes to what in G11's games (2026-10-28).

    py -3.12 docs/results/raw/g11-promotions.py > docs/results/raw/g11-promotions.log

Every promotion move (UCI ending in q/r/b/n) in the three G11 games files,
counted by the engine that played it. Openings are book moves and have no
promotions. This counts what was played, not why.
"""

import collections
import gzip
import json

FILES = {
    'sprt (gen1 vs gen0, 20k nodes)': 'docs/results/raw/g11-sprt-games.jsonl.gz',
    'movetime (gen1 vs gen0, 50 ms)': 'docs/results/raw/g11-movetime-games.jsonl.gz',
    'classic (gen1 vs Classic, 20k nodes)': 'docs/results/raw/g11-classic-games.jsonl.gz',
    # The same opponent and conditions for gen0 (G6, ledger rows 47-48).
    'G6 nodes (gen0 vs Classic, 20k nodes)': 'docs/results/raw/g6-nodes-games.jsonl.gz',
    'G6 movetime (gen0 vs Classic, 50 ms)': 'docs/results/raw/g6-movetime-games.jsonl.gz',
}

for label, path in FILES.items():
    counts = collections.defaultdict(collections.Counter)
    with gzip.open(path, 'rt', encoding='utf-8') as f:
        for line in f:
            g = json.loads(line)
            if g['type'] != 'game':
                continue
            # The first move after the book is White's if the book has an even length.
            first_white = len(g['opening']) % 2 == 0
            for i, mv in enumerate(g['moves']):
                if len(mv) == 5:
                    white = (i % 2 == 0) == first_white
                    counts[g['white'] if white else g['black']][mv[4]] += 1
    print(f'== {label}')
    for engine in sorted(counts):
        c = counts[engine]
        total = sum(c.values())
        under = total - c['q']
        print(f'{engine:8s} promotions {total:4d}: q {c["q"]:4d}  r {c["r"]:3d}  n {c["n"]:3d}  b {c["b"]:3d}'
              f'   under {under} ({100 * under / total:.1f}%)')
