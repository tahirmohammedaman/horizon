#!/usr/bin/env python3
"""G13: how often real games reached K+R vs K or K+Q vs K (any position), and how they ended.

    py -3.12 docs/results/raw/g13-three-piece-count.py FILE... > docs/results/raw/g13-three-piece-count.log
"""
import collections
import json
import sys

for path in sys.argv[1:]:
    games = [json.loads(x) for x in open(path, encoding='utf-8')]
    games = [g for g in games if g.get('type') == 'game']
    hit = collections.Counter()
    for g in games:
        for fen in g['fens'] + [g['final_fen']]:
            board = fen.split()[0]
            pieces = sorted(c for c in board if c.isalpha())
            if len(pieces) == 3 and ''.join(p.upper() for p in pieces if p.upper() not in 'K') in ('R', 'Q'):
                hit[g['reason']] += 1
                break
    print(f"{path.split('/')[-1]}: {sum(hit.values())} of {len(games)} games reached KRK/KQK; endings {dict(hit)}")
