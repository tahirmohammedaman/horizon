#!/usr/bin/env python3
"""Referee the tables with Stockfish, which has no tablebases here (G16).

    python3 testing/tablebase/stockfish_check.py TB STOCKFISH NODES STARTS... > LOG

For each start, ask for a mate score and compare it with the table. Stockfish
reporting a longer mate is only a search that stopped early. Stockfish
reporting a *shorter* mate than the table would be proof the table is wrong.
"""

import collections
import re
import subprocess
import sys

tb, stockfish, nodes = sys.argv[1], sys.argv[2], int(sys.argv[3])
eng = subprocess.Popen([stockfish], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def send(line: str) -> None:
    eng.stdin.write(line + "\n")


def until(prefix: str) -> list[str]:
    seen = []
    while True:
        line = eng.stdout.readline()
        if not line:
            raise SystemExit("stockfish went away")
        seen.append(line.strip())
        if line.startswith(prefix):
            return seen


send("uci")
until("uciok")
send("setoption name Threads value 1")
send("setoption name Hash value 64")
send("isready")
until("readyok")

for path in sys.argv[4:]:
    tally: collections.Counter = collections.Counter()
    for row in open(path, encoding="ascii"):
        fen = row.rstrip("\n").split("|")[5]
        out = subprocess.run([tb, "probe", fen], capture_output=True, text=True, check=True).stdout
        want = int(re.search(r"mate in (\d+)", out.splitlines()[0]).group(1))
        send("ucinewgame")
        send(f"position fen {fen}")
        send(f"go nodes {nodes}")
        got = None
        for line in until("bestmove"):
            match = re.search(r"score mate (-?\d+)", line)
            if match:
                got = abs(int(match.group(1)))
        if got is None:
            verdict = "no mate score"
        elif got == want:
            verdict = "same"
        elif got > want:
            verdict = "stockfish longer"
        else:
            verdict = "STOCKFISH SHORTER"
            print(f"SHORTER: {fen}: table {want}, stockfish {got}", flush=True)
        tally[verdict] += 1
    print(f"{path.rsplit('/', 1)[-1]}: {sum(tally.values())} positions at {nodes} nodes: {dict(tally)}", flush=True)
send("quit")
