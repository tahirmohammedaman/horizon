#!/usr/bin/env python3
"""G13: per-level details of the rating anchor's games files.

    py -3.12 docs/results/raw/g13-anchor-details.py FILE... > docs/results/raw/g13-anchor-details.log

For each file (run_match.py --games, engine A is ours): the first win and
first loss for A in the order games ended, the ending counts, time
forfeits, A's think time per move (mean, median, max) by game phase, and
the longest single think.
"""

import json
import statistics as st
import sys

for path in sys.argv[1:]:
    rows = [json.loads(x) for x in open(path, encoding='utf-8')]
    head, games = rows[0], [r for r in rows if r.get('type') == 'game']
    a = head['a']
    games.sort(key=lambda g: g['time'])
    print(f"== {path.split('/')[-1]}: {a} vs {head['b']}, {head['go']}, {len(games)} games")
    firsts = {}
    for g in games:
        n = 2 * g['pair'] + g['game'] + 1
        if g['result'] == '1/2-1/2':
            continue
        won = (g['result'] == '1-0') == (g['white'] == a)
        key = 'first win' if won else 'first loss'
        if key not in firsts:
            firsts[key] = f"game {n} ({'White' if g['white'] == a else 'Black'}, {g['reason']}, {len(g['moves']) // 2} moves, ended {g['time'] - head['started']:.0f} s in)"
    for k in ('first win', 'first loss'):
        print(f'  {k}: {firsts.get(k, "none")}')
    forfeits = sum('time' in g['reason'] for g in games)
    print(f'  time forfeits: {forfeits}')
    mine, opening, middle, late = [], [], [], []
    longest = (0, None)
    for g in games:
        n = 2 * g['pair'] + g['game'] + 1
        for i, (fen, ms) in enumerate(zip(g['fens'], g['ms'])):
            if ms is None or (fen.split()[1] == 'w') != (g['white'] == a):
                continue
            mine.append(ms)
            (opening if i < 30 else middle if i < 80 else late).append(ms)
            if ms > longest[0]:
                longest = (ms, f'game {n}, move {fen.split()[5]}')
    print(f'  {a} think time: mean {st.mean(mine):.0f} ms, median {st.median(mine):.0f}, max {longest[0]} ms ({longest[1]})')
    for name, v in (('plies 1-30', opening), ('31-80', middle), ('81+', late)):
        if v:
            print(f'    {name}: mean {st.mean(v):.0f} ms over {len(v)} moves')
