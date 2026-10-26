"""Why the gen1 datagen games look weak: tallies over the sampled games.

    py -3.12 docs/results/raw/g10-datagen-strength.py docs/results/raw/g10-datagen-sample-games.jsonl.gz [FENS_OUT]

Prints how the games ended, the search depth reached at 5000 nodes, and the
games drawn (fifty-move rule or ply cap) with one side a rook or more up.
With FENS_OUT it also writes, for each of those, the position where the final
shuffle began (halfmove clock 0) for g10-datagen-strength.sh to score.
"""

import collections
import gzip
import json
import statistics
import sys

VALUE = {"p": 1, "n": 3, "b": 3, "r": 5, "q": 9, "k": 0}


def material(fen: str) -> tuple[int, int, str]:
    board = fen.split()[0]
    white = sum(VALUE[c.lower()] for c in board if c.isupper())
    black = sum(VALUE[c] for c in board if c.islower())
    pieces = "".join(sorted((c for c in board if c.isalpha() and c.lower() != "k"), key="QRBNPqrbnp".index))
    return white, black, "K" + "".join(c for c in pieces if c.isupper()) + "vK" + "".join(c for c in pieces if c.islower()).upper()


games = [g for g in map(json.loads, gzip.open(sys.argv[1], "rt")) if g.get("type") == "game"]
print(f"{len(games)} sampled games (one in 500 of the run)\n")

print("== how they ended")
for (result, reason), n in collections.Counter((g["result"], g["reason"]) for g in games).most_common():
    print(f"{n:6d}  {result:8s} {reason}")

depths = [d for g in games for d in g["depths"] if d]
print(f"\n== depth per move at 5000 nodes: {len(depths)} moves, mean {statistics.mean(depths):.2f}, "
      f"median {statistics.median(depths)}, min {min(depths)}, max {max(depths)}")

won = []
for g in games:
    if g["reason"] not in ("draw-fifty", "ply cap"):
        continue
    w, b, sig = material(g["final_fen"])
    if abs(w - b) >= 5:
        won.append((g, w - b, sig))
drawish = sum(1 for g in games if g["reason"] in ("draw-fifty", "ply cap"))
print(f"\n== drawn by fifty-move rule or ply cap: {drawish}; with one side >= a rook up at the end: {len(won)}")
for sig, n in collections.Counter(s for _, _, s in won).most_common(15):
    print(f"{n:6d}  {sig}")

saw_mate = sum(1 for g, _, _ in won if any(m is not None for m in g["mates"]))
print(f"\n{saw_mate} of {len(won)} saw a mate score at some point in the game")

if len(sys.argv) > 2:
    with open(sys.argv[2], "w") as out:
        for g, edge, sig in won:
            fens = g["fens"]
            start = max(i for i, f in enumerate(fens) if f.split()[4] == "0")
            out.write(f"{g['number']}|{g['reason']}|{edge}|{sig}|{len(fens) - start}|{fens[start]}\n")
