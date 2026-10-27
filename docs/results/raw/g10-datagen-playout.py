"""Play out the shuffle-start positions of won-but-drawn datagen games.

    python3 docs/results/raw/g10-datagen-playout.py BIN EVAL NODES STARTS > LOG

STARTS is g10-datagen-shuffle-starts.txt (from g10-datagen-strength.py).
EVAL is NNUE (the net in $NET, default gen0) or Classic. The same engine plays both sides from the
position where the game's final fifty-move stretch began, at a fixed node
count, until the engine's `status` reports a result. Rules are the engine's.
"""

import collections
import os
import subprocess
import sys

binary, evalmode, nodes, starts = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
eng = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def send(line: str) -> None:
    eng.stdin.write(line + "\n")


def until(prefix: str) -> str:
    while True:
        line = eng.stdout.readline()
        if line.startswith(prefix):
            return line.strip()


send("uci")
until("uciok")
if evalmode == "NNUE":
    send(f"setoption name EvalFile value {os.environ.get('NET', 'nets/gen0/final.hnn')}")
send(f"setoption name EvalMode value {evalmode}")
send("isready")
until("readyok")

tally = collections.Counter()
for row in open(starts):
    number, reason, edge, sig, _, fen = row.rstrip("\n").split("|")
    send("ucinewgame")
    moves: list[str] = []
    while True:
        pos = f"position fen {fen}" + (" moves " + " ".join(moves) if moves else "")
        send(pos)
        send("status")
        result = until("status").split(" result ")[1].split()[0]
        if result != "none":
            break
        send(f"go nodes {nodes}")
        moves.append(until("bestmove").split()[1])
    strong = "white" if int(edge) > 0 else "black"
    # Checkmate ends with the mated side to move: the stronger side won if
    # the side to move is the weaker one.
    side = "white" if fen.split()[1] == "w" else "black"
    mated = side if len(moves) % 2 == 0 else ("black" if side == "white" else "white")
    outcome = ("won" if mated != strong else "LOST") if result == "checkmate" else result
    tally[outcome] += 1
    print(f"{number}\t{sig}\t{outcome}\t{len(moves)} plies", flush=True)

send("quit")
print(f"\n== {evalmode} at {nodes} nodes, {sum(tally.values())} positions: " + ", ".join(f"{k} {v}" for k, v in tally.most_common()))
