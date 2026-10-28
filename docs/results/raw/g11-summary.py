#!/usr/bin/env python3
"""G11 numbers from the overnight run's files (2026-10-28).

    py -3.12 docs/results/raw/g11-summary.py > docs/results/raw/g11-summary.log

Reads data/gen1-train.log, data/gen1-gpu.csv + data/gen1-gpu-2.csv and the
three games files. Prints the loss curve at round epochs, pos/s, the GPU
record (busy, memory, power, energy), and the SPRT's game times (when its
last games ended).
"""

import json
import re
import statistics as st
from datetime import datetime

# --- training ---------------------------------------------------------------
rows = []
for line in open('data/gen1-train.log', encoding='utf-8'):
    m = re.match(r'epoch\s+(\d+)\s+train ([\d.]+)\s+valid ([\d.]+)\s+lr ([\d.e+-]+)\s+([\d,]+) pos/s', line)
    if m:
        rows.append((int(m[1]), float(m[2]), float(m[3]), m[4], int(m[5].replace(',', ''))))
print(f'training: {len(rows)} epoch lines, epochs {rows[0][0]}..{rows[-1][0]}')
print('| epoch | train | valid | lr | pos/s |')
for e, tr, va, lr, ps in rows:
    if e in (1, 10, 25, 50, 66, 67, 75, 100, 125, 150, 175, 200):
        print(f'| {e} | {tr:.6f} | {va:.6f} | {lr} | {ps:,} |')
best = min(rows, key=lambda r: r[2])
print(f'lowest valid {best[2]:.6f} at epoch {best[0]}; last {rows[-1][2]:.6f}')
pos = [r[4] for r in rows]
print(f'pos/s over all epochs: mean {st.mean(pos):,.0f}, median {st.median(pos):,.0f}, '
      f'min {min(pos):,} (epoch {rows[pos.index(min(pos))][0]}), max {max(pos):,}')
late = [r[4] for r in rows if r[0] >= 9]
print(f'pos/s epochs 9-200 (no footage work beside it): mean {st.mean(late):,.0f}')

stamps = [l for l in open('data/gen1-train.log', encoding='utf-8') if l.startswith('== ')]
for s in stamps:
    print('  ', s.strip()[:90])
t = lambda s: datetime.fromisoformat(s)
wall = t('2026-10-28T00:34:58') - t('2026-10-27T16:06:13')
down = t('2026-10-27T18:55:30') - t('2026-10-27T18:49:58')
print(f'wall {wall}, stopped {down}, running {wall - down}')

# --- GPU --------------------------------------------------------------------
def gpu(path):
    out = []
    for line in open(path, encoding='utf-8').read().splitlines()[1:]:
        p = [x.strip() for x in line.split(',')]
        try:
            ts = datetime.strptime(p[0], '%Y/%m/%d %H:%M:%S.%f')
            out.append((ts, float(p[1].split()[0]), float(p[2].split()[0]), float(p[3].split()[0])))
        except (ValueError, IndexError):
            print(f'  {path}: skipped {line!r}')
    return out

samples = []
for path in ('data/gen1-gpu.csv', 'data/gen1-gpu-2.csv'):
    g = gpu(path)
    print(f'{path}: {len(g)} samples, {g[0][0]} .. {g[-1][0]}')
    samples += g
busy = [s for s in samples if s[1] > 0]
print(f'GPU, {len(samples)} samples: busy mean {st.mean(s[1] for s in samples):.1f}% '
      f'(nonzero samples {len(busy)}, mean {st.mean(s[1] for s in busy):.1f}%), '
      f'memory {min(s[2] for s in samples):.0f}-{max(s[2] for s in samples):.0f} MiB, '
      f'power mean {st.mean(s[3] for s in samples):.1f} W, max {max(s[3] for s in samples):.1f} W')
joules = 0.0
for a, b in zip(samples, samples[1:]):
    dt = (b[0] - a[0]).total_seconds()
    if dt <= 10:  # skip the gap 18:50-19:29, which has no record
        joules += a[3] * dt
covered = sum(min((b[0] - a[0]).total_seconds(), 10) for a, b in zip(samples, samples[1:])
              if (b[0] - a[0]).total_seconds() <= 10)
print(f'GPU board energy over the {covered / 3600:.2f} h with samples: {joules / 3.6e6:.2f} kWh')

# --- games ------------------------------------------------------------------
for path in ('data/g11-sprt.jsonl', 'data/g11-classic-games.jsonl', 'data/g11-movetime-games.jsonl'):
    recs = [json.loads(l) for l in open(path, encoding='utf-8')]
    head = recs[0]
    games = [r for r in recs if r['type'] == 'game']
    end = [r for r in recs if r['type'] == 'end']
    times = sorted(g['time'] - head['started'] for g in games)
    plies = [len(g['moves']) for g in games]
    print(f'{path}: {len(games)} games; plies mean {st.mean(plies):.1f}, median {st.median(plies)}; '
          f'game ends at {times[0]:.0f}..{times[-1]:.0f} s, run end {end[0]["time"] - head["started"]:.0f} s'
          if end else f'{path}: {len(games)} games')
    if 'sprt' in path:
        print('  last 45 game end times (s):', ' '.join(f'{x:.0f}' for x in times[-45:]))
        slow = sorted(games, key=lambda g: g['time'])[-5:]
        for g in slow:
            print(f'  pair {g["pair"]} game {g["game"]}: {len(g["moves"])} plies, {g["reason"]}, '
                  f'ended {g["time"] - head["started"]:.0f} s')
