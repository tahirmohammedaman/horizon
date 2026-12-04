#!/usr/bin/env python3
"""G23: compare HorizonClassic and HorizonNN on a test suite.

    py -3.12 docs/results/raw/g23-epd-compare.py SUITE MS [MS2]

Reads docs/results/raw/g23-epd-{classic,nn}-SUITE-MS.log (the output of
`horizon epd ... --out`). Prints each engine's score, the positions both,
neither and only one of them solved, with the move each played. For ERET,
it also prints the score by theme (the second part of the id, "ERET 002 -
Zugzwang"). With MS2, it prints what changed between MS and MS2 for each
engine.
"""

import re
import sys
from collections import defaultdict

suite, ms = sys.argv[1], sys.argv[2]
ms2 = sys.argv[3] if len(sys.argv) > 3 else None
# The id is padded to 26 characters, and longer ones push the columns over.
LINE = re.compile(r'^(?P<id>.+?)\s+(?P<ok>ok|MISS)\s+(?P<played>\S+)\s+(?P<kind>bm|am) (?P<sol>.*?)  '
                  r'depth (?P<depth>\d+) score (?P<score>(?:cp|mate) -?\d+) found (?P<found>.*)$')


def load(engine, t):
    rows = {}
    for line in open(f'docs/results/raw/g23-epd-{engine}-{suite}-{t}.log', encoding='utf-8'):
        m = LINE.match(line.rstrip('\n'))
        if m:
            d = m.groupdict()
            d['id'] = d['id'].strip()
            d['ok'] = d['ok'] == 'ok'
            rows[d['id']] = d
    return rows


def theme(pid):
    return pid.split(' - ', 1)[1].strip() if ' - ' in pid else '(none)'


def show(title, ids, c, n):
    print(f'  {title}: {len(ids)}')
    for i in ids:
        print(f'    {i:26} {c[i]["kind"]} {c[i]["sol"]:16} Classic {c[i]["played"]:8} '
              f'({c[i]["score"]}, d{c[i]["depth"]})  NN {n[i]["played"]:8} ({n[i]["score"]}, d{n[i]["depth"]})')


c, n = load('classic', ms), load('nn', ms)
ids = list(c)
assert ids == list(n), 'the two logs hold different positions'
both = [i for i in ids if c[i]['ok'] and n[i]['ok']]
only_c = [i for i in ids if c[i]['ok'] and not n[i]['ok']]
only_n = [i for i in ids if n[i]['ok'] and not c[i]['ok']]
neither = [i for i in ids if not c[i]['ok'] and not n[i]['ok']]
mean_depth = lambda r: sum(int(x['depth']) for x in r.values()) / len(r)
print(f'== {suite} at {ms} ms: {len(ids)} positions')
print(f'  Classic {len(both) + len(only_c)}, NN {len(both) + len(only_n)}; both {len(both)}, '
      f'neither {len(neither)}; mean depth Classic {mean_depth(c):.1f}, NN {mean_depth(n):.1f}')
show('only Classic', only_c, c, n)
show('only NN', only_n, c, n)

if suite == 'eret':
    by = defaultdict(lambda: [0, 0, 0])
    for i in ids:
        t = by[theme(i)]
        t[0] += 1
        t[1] += c[i]['ok']
        t[2] += n[i]['ok']
    print('  by theme: positions, Classic, NN')
    for k, (tot, a, b) in sorted(by.items(), key=lambda kv: -kv[1][0]):
        print(f'    {k:24} {tot:3} {a:4} {b:4}')

if ms2:
    for eng, r1 in (('classic', c), ('nn', n)):
        r2 = load(eng, ms2)
        gained = [i for i in ids if r2[i]['ok'] and not r1[i]['ok']]
        lost = [i for i in ids if r1[i]['ok'] and not r2[i]['ok']]
        print(f'  {eng} {ms} -> {ms2} ms: {sum(r1[i]["ok"] for i in ids)} -> {sum(r2[i]["ok"] for i in ids)}, '
              f'gained {len(gained)}, lost {len(lost)}' + (f' ({", ".join(lost)})' if lost else ''))
