#!/usr/bin/env python3
"""G23: replay one of the anchor's long thinks, with the engine's info lines.

    python3 docs/results/raw/g23-repro.py BIN classic|nn WTIME BTIME "MOVES..."

Fresh engine, `ucinewgame`, `position startpos moves MOVES`, then
`go wtime WTIME btime BTIME winc 600 binc 600`. Prints every info line with
the time it arrived, then bestmove and the total think time.
"""

import subprocess
import sys
import time

binary, mode, wtime, btime, moves = sys.argv[1:6]
p = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def send(s):
    p.stdin.write(s + '\n')
    p.stdin.flush()


def wait(token):
    for line in p.stdout:
        if line.startswith(token):
            return line


send('uci')
wait('uciok')
send('setoption name Hash value 64')
if mode == 'nn':
    send('setoption name EvalFile value nets/gen2/final.hnn')
    send('setoption name EvalMode value NNUE')
send('ucinewgame')
send('isready')
wait('readyok')
send(f'position startpos moves {moves}')
t0 = time.monotonic()
send(f'go wtime {wtime} btime {btime} winc 600 binc 600')
for line in p.stdout:
    ms = (time.monotonic() - t0) * 1000
    if line.startswith('info') and ' pv ' in line:
        f = line.split()
        get = lambda k: f[f.index(k) + 1] if k in f else '-'
        sc = ' '.join(f[f.index('score') + 1:f.index('score') + 3])
        print(f'{ms:7.0f} ms  depth {get("depth"):>2}  {sc:>9}  nodes {get("nodes"):>10}  time {get("time"):>6}  pv {" ".join(f[f.index("pv") + 1:][:4])}')
    elif line.startswith('bestmove'):
        print(f'{ms:7.0f} ms  {line.strip()}')
        break
send('quit')
