#!/usr/bin/env python3
"""G13: lone-king playout results by ending class (both colours merged).

    py -3.12 docs/results/raw/g13-playout-classes.py > docs/results/raw/g13-playout-classes.log

Reads the g10-datagen-playout.py logs (id, material, result, plies; tab-separated).
"""

import collections

LOGS = ['g10-playout-classic-5k.log', 'g10-playout-gen0-5k.log', 'g10-playout-gen0-50k.log', 'g11-playout-gen1-5k.log', 'g13-playout-gen2-5k.log',
        'g13-playout-gen1-100k.log', 'g13-playout-gen2-100k.log']
for name in LOGS:
    try:
        lines = open('docs/results/raw/' + name, encoding='utf-8')
    except FileNotFoundError:
        print(f'{name}: not found')
        continue
    seen, won = collections.Counter(), collections.Counter()
    for line in lines:
        p = line.rstrip('\n').split('\t')
        if len(p) < 3:
            continue
        k = p[1].replace('KvKR', 'KRvK').replace('KvKQ', 'KQvK')
        cls = k if k in ('KRvK', 'KQvK') else 'other'
        seen[cls] += 1
        won[cls] += p[2] == 'won'
    total = sum(won.values()), sum(seen.values())
    print(f'{name}: won {total[0]}/{total[1]}; ' + ', '.join(f'{c} {won[c]}/{seen[c]}' for c in ('KRvK', 'KQvK', 'other')))
