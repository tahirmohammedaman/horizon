#!/usr/bin/env python3
"""G13: gen2's training numbers from its log and GPU record (2026-10-30).

    py -3.12 docs/results/raw/g13-train-summary.py > docs/results/raw/g13-train-summary.log

Reads docs/results/raw/g13-gen2-train.log and g13-gen2-gpu.csv.gz. Prints
the loss curve at round epochs, pos/s, wall time and the GPU record (busy,
memory, power, energy) inside the training window. Mirrors g11-summary.py.
"""

import csv
import gzip
import io
import re
import statistics as st
from datetime import datetime

RAW = 'docs/results/raw/'
rows, marks = [], []
for line in open(RAW + 'g13-gen2-train.log', encoding='utf-8'):
    m = re.match(r'epoch\s+(\d+)\s+train ([\d.]+)\s+valid ([\d.]+)\s+lr ([\d.e+-]+)\s+([\d,]+) pos/s', line)
    if m:
        rows.append((int(m[1]), float(m[2]), float(m[3]), m[4], int(m[5].replace(',', ''))))
    elif line.startswith('== '):
        marks.append(line.rstrip())
print(f'training: {len(rows)} epoch lines, epochs {rows[0][0]}..{rows[-1][0]}')
print('| epoch | train | valid | lr | pos/s |')
for e, tr, va, lr, ps in rows:
    if e in (1, 10, 25, 50, 75, 100, 125, 150, 175, 200):
        print(f'| {e} | {tr:.6f} | {va:.6f} | {lr} | {ps:,} |')
best = min(rows, key=lambda r: r[2])
print(f'lowest valid {best[2]:.6f} at epoch {best[0]}; last {rows[-1][2]:.6f}')
ps = [r[4] for r in rows]
print(f'pos/s over all epochs: mean {st.mean(ps):,.0f}, median {st.median(ps):,.0f}, '
      f'min {min(ps):,} (epoch {ps.index(min(ps)) + 1}), max {max(ps):,} (epoch {ps.index(max(ps)) + 1})')
for m in marks:
    print('  ', m[:100])
t0 = datetime.fromisoformat(marks[0].split()[1])
t1 = datetime.fromisoformat(marks[-1].split()[1])
print(f'wall {t1 - t0} (one start, one exit)')

samples = []
with gzip.open(RAW + 'g13-gen2-gpu.csv.gz', 'rt') as f:
    for r in list(csv.reader(f))[1:]:
        try:
            ts = datetime.strptime(r[0].strip(), '%Y/%m/%d %H:%M:%S.%f')
            samples.append((ts, float(r[1].split()[0]), float(r[2].split()[0]), float(r[3].split()[0])))
        except (ValueError, IndexError):
            continue
inside = [s for s in samples if t0 <= s[0] <= t1]
energy = sum(b[3] * (b[0] - a[0]).total_seconds() for a, b in zip(inside, inside[1:]))
span = (inside[-1][0] - inside[0][0]).total_seconds() / 3600
print(f'GPU, {len(inside)} samples {inside[0][0]} .. {inside[-1][0]}: busy mean {st.mean(s[1] for s in inside):.1f}%, '
      f'memory {min(s[2] for s in inside):.0f}-{max(s[2] for s in inside):.0f} MiB, '
      f'power mean {st.mean(s[3] for s in inside):.1f} W, max {max(s[3] for s in inside):.1f} W')
print(f'GPU board energy over the {span:.2f} h with samples: {energy / 3.6e6:.2f} kWh')
