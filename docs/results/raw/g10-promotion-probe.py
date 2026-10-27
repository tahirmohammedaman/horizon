"""G10: does gen0 see a new queen as worth more than a new rook?

    python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl   (in WSL)

For every underpromotion in the samples, plays the promotion to a queen and
to the piece chosen, and asks gen0 (data/bin/g14_1176c5d, nets/gen0/final.hnn)
for its static eval and a 5,000-node search of the position after each. Both
are from the promoting side's view (the engine reports the side to move's).
MODE=Classic runs the same probe on the handcrafted eval, as a control.
NET=nets/gen1/final.hnn probes another net (G11).
"""
import json
import subprocess
import sys

eng = subprocess.Popen(["data/bin/g14_1176c5d"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def send(s):
    eng.stdin.write(s + "\n")


def until(prefix):
    while True:
        line = eng.stdout.readline()
        if line.startswith(prefix):
            return line


send("uci"); until("uciok")
import os
MODE = os.environ.get("MODE", "NNUE")
send(f"setoption name EvalFile value {os.environ.get('NET', 'nets/gen0/final.hnn')}")
send(f"setoption name EvalMode value {MODE}")
send("isready"); until("readyok")


def probe(fen, move):
    send(f"position fen {fen} moves {move}")
    send("eval")
    ev = -int(until("evaluation").split()[1])
    send("go nodes 5000")
    score = None
    while True:
        line = eng.stdout.readline()
        if " score cp " in line:
            score = -int(line.split(" score cp ")[1].split()[0])
        elif " score mate " in line:
            score = "mate"
        if line.startswith("bestmove"):
            return ev, score


games = [json.loads(x) for x in open(sys.argv[1])]
rows = []
for g in games:
    if g["type"] != "game":
        continue
    for i, m in enumerate(g["moves"]):
        if len(m) == 5 and m[4] in "nbr":
            q = probe(g["fens"][i], m[:4] + "q")
            u = probe(g["fens"][i], m)
            rows.append((m[4], q, u))
            print(f"game {g['number']} {m}: queen eval {q[0]} search {q[1]} | {m[4]} eval {u[0]} search {u[1]}", flush=True)

for piece in "rnb":
    r = [x for x in rows if x[0] == piece]
    if not r:
        continue
    d = sorted(x[1][0] - x[2][0] for x in r)
    print(f"{piece}: {len(r)} cases; static eval, queen minus {piece}: median {d[len(d) // 2]} cp, "
          f"min {d[0]}, max {d[-1]}; queen's static eval lower in {sum(v < 0 for v in d)}")
send("quit")
