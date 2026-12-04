#!/usr/bin/env python3
"""G23: the per-move time profile of one engine in a timed games file.

    py -3.12 docs/results/raw/g23-time-profile.py FILE[.gz] NAME [BASE_MS INC_MS]

For every move NAME made, the clock it had (rebuilt from the start clock,
the increments and its own think times), the soft budget the time manager
of g16b_548f538 gives that clock (remaining/30 + 3/4 inc), and the think
time. Prints the think time by move number (mean, p90, max, and the mean
ratio to the soft budget), how many moves ran past 2x and 4x soft; by ten
moves at a time, the median clock, the share of moves that ended on the
hard limit (remaining/4: think >= hard - 3 ms), the mean hard/soft ratio
and the mean depth reported; and the ten longest thinks with their clocks
and depths. The clock is rebuilt from the think times the harness
measured, so it is a few ms per move off the engine's own.
"""

import gzip
import json
import statistics as st
import sys

path, name = sys.argv[1], sys.argv[2]
base = int(sys.argv[3]) if len(sys.argv) > 3 else 60000
inc = int(sys.argv[4]) if len(sys.argv) > 4 else 600

opener = gzip.open if path.endswith('.gz') else open
rows = [json.loads(x) for x in opener(path, 'rt', encoding='utf-8')]
games = [r for r in rows if r.get('type') == 'game']

by_move = {}
by_ten = {}
allr = []
longest = []
over2 = over4 = total = 0
for g in games:
    clock = base
    n = 2 * g['pair'] + g['game'] + 1
    own = 0
    for fen, ms, d in zip(g['fens'], g['ms'], g['depths']):
        if ms is None or (fen.split()[1] == 'w') != (g['white'] == name):
            continue
        own += 1
        usable = max(1, clock - 20)
        soft = usable // 30 + inc * 3 // 4
        hard = usable // 4
        r = ms / soft
        by_move.setdefault(min(own, 41), []).append((ms, r))
        allr.append(r)
        total += 1
        over2 += r > 2
        over4 += r > 4
        longest.append((ms, n, fen.split()[5], own, clock, soft, hard, d))
        by_ten.setdefault(min((own - 1) // 10, 9), []).append((clock, ms >= hard - 3, hard / soft, d or 0))
        clock = clock - ms + inc

print(f'== {path.split("/")[-1]}: {name}, {len(games)} games, {total} moves')
print(f'  think/soft: mean {st.mean(allr):.2f}, median {st.median(allr):.2f}; '
      f'> 2x soft: {over2} ({100 * over2 / total:.1f}%), > 4x soft: {over4} ({100 * over4 / total:.1f}%)')
print('  own move #: mean ms, p90 ms, max ms, mean think/soft')
for k in sorted(by_move):
    v = sorted(x[0] for x in by_move[k])
    rr = st.mean(x[1] for x in by_move[k])
    label = f'{k:>3}' if k < 41 else '41+'
    if k <= 15 or k % 5 == 0 or k == 41:
        print(f'   {label}: {st.mean(v):6.0f} {v[int(0.9 * (len(v) - 1))]:6d} {v[-1]:6d}   {rr:.2f}')
print('  own moves: n, median clock, ended on the hard limit, mean hard/soft, mean depth')
for k in sorted(by_ten):
    v = by_ten[k]
    label = f'{10 * k + 1}-{10 * k + 10}' if k < 9 else '91+'
    print(f'   {label:>7}: {len(v):5d} {st.median(x[0] for x in v):7.0f} '
          f'{100 * sum(x[1] for x in v) / len(v):5.1f}% {st.mean(x[2] for x in v):5.2f} '
          f'{st.mean(x[3] for x in v):5.1f}')
print('  longest thinks: ms, game, fullmove, own move #, clock, soft, hard, depth')
for t in sorted(longest, reverse=True)[:10]:
    print('   ', *t)
