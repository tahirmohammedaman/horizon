#!/usr/bin/env python3
"""G16b: the bug clip's position, played by the fixed engine.

Starts from data/tablebase/clip-claim-fen.txt (game 56:1 of ledger row 75):
HorizonClassic has the lone king, gen2 the rook, at 250 ms a move (the real
game's mean think). The rules come from the engine: `go` returns no move when
the game is over, and a repetition or the fifty-move rule is counted here only
from what the engine reports. Writes the moves and claims for `show`.
"""
import re
import subprocess

R = "/mnt/c/Users/tahir/projects/horizon"
BIN = f"{R}/data/bin/g16b_548f538"
T = f"{R}/data/tablebase"


class Engine:
    def __init__(self, options):
        self.p = subprocess.Popen([BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.send("uci")
        self.until("uciok")
        for o in options:
            self.send(o)
        self.send("isready")
        self.until("readyok")

    def send(self, s):
        self.p.stdin.write(s + "\n")

    def until(self, word):
        lines = []
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise SystemExit("engine died")
            lines.append(line.strip())
            if line.startswith(word):
                return lines


fen = open(f"{T}/clip-claim-fen.txt").read().strip()
nn = Engine([f"setoption name EvalFile value {R}/nets/gen2/final.hnn", "setoption name EvalMode value NNUE"])
cl = Engine(["setoption name EvalMode value Classic"])
moves, claims = [], []
for ply in range(120):
    e = cl if ply % 2 == 0 else nn
    e.send(f"position fen {fen} moves {' '.join(moves)}")
    e.send("go movetime 250")
    lines = e.until("bestmove")
    best = lines[-1].split()[1]
    if best in ("(none)", "0000"):
        break
    moves.append(best)
    if e is nn:
        scores = [l for l in lines if " score " in l]
        m = re.search(r"score mate (-?\d+)", scores[-1]) if scores else None
        depth = re.search(r" depth (\d+)", scores[-1]).group(1) if scores else "?"
        claims.append(m.group(1) if m else "-")
        print(f"gen2 {best} depth {depth} mate {claims[-1]}", flush=True)
for e in (nn, cl):
    e.send("quit")
open(f"{T}/clip-after-moves.txt", "w").write(" ".join(moves))
open(f"{T}/clip-after-claims.txt", "w").write(" ".join(claims))
print(len(moves), "plies")
