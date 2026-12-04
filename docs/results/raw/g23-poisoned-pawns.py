#!/usr/bin/env python3
"""G23: ERET's two "poisoned pawn" positions, refereed by Stockfish 19.

    python3 docs/results/raw/g23-poisoned-pawns.py STOCKFISH [SECONDS]

For each position, Stockfish searches each of the moves the engines played
on its own (`go movetime ... searchmoves MOVE`), and the whole position
with no restriction. It prints the last info line of each: depth, score
from the side to move, and the PV.
"""
import subprocess
import sys

sf = sys.argv[1]
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 10
CASES = [
    ('ERET 028 (am Rxb7)', '4rrk1/Rpp3pp/6q1/2PPn3/4p3/2N5/1P2QPPP/5RK1 w - - 0 1', ['a7b7', 'a7a4']),
    ('ERET 092 (am Qxg2)', 'r1b2rk1/ppp3p1/4p2p/4Qpq1/3P4/2PB4/PPK2PPP/R6R b - - 0 1', ['g5g2', 'c8d7', 'f8f7']),
]

p = subprocess.Popen([sf], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def send(s):
    p.stdin.write(s + '\n')


def go(fen, moves):
    send('ucinewgame')
    send(f'position fen {fen}')
    send(f'go movetime {int(secs * 1000)}' + (' searchmoves ' + ' '.join(moves) if moves else ''))
    last = ''
    for line in p.stdout:
        if line.startswith('info') and ' pv ' in line and 'multipv 1' in line or (line.startswith('info') and ' pv ' in line and 'multipv' not in line):
            last = line.strip()
        if line.startswith('bestmove'):
            break
    w = last.split()
    get = lambda k: w[w.index(k) + 1] if k in w else '?'
    score = ' '.join(w[w.index('score') + 1:w.index('score') + 3]) if 'score' in w else '?'
    pv = ' '.join(w[w.index('pv') + 1:][:8]) if 'pv' in w else ''
    return f'depth {get("depth")} score {score} pv {pv}'


send('uci')
send('setoption name Threads value 1')
send('setoption name Hash value 256')
send('isready')
for line in p.stdout:
    if line.startswith('readyok'):
        break
print(f'Stockfish: {sf}, {secs:g} s a search, 1 thread, 256 MB hash; scores from the side to move')
for name, fen, moves in CASES:
    print(f'== {name}: {fen}')
    for m in moves:
        print(f'  only {m:5}: {go(fen, [m])}')
    print(f'  free      : {go(fen, [])}')
send('quit')
