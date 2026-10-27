"""G10: a one-screen summary of sampled self-play games, for checking by hand.

    py -3.12 docs/results/raw/g10-game-summary.py data/gen1-games.jsonl NUMBER [FROM TO]

Prints opening, ending, and per ply in [FROM, TO): FEN, move, mover's score.
"""
import json
import sys

want = int(sys.argv[2])
lo, hi = (int(sys.argv[3]), int(sys.argv[4])) if len(sys.argv) > 4 else (None, None)
for x in open(sys.argv[1]):
    g = json.loads(x)
    if g.get("number") != want:
        continue
    print("opening", " ".join(g["opening"]), "|", g["result"], g["reason"], len(g["moves"]), "plies after the walk")
    print("final", g["final_fen"])
    mates = [(i, m) for i, m in enumerate(g["mates"]) if m is not None]
    print("first mate score", mates[:1], "| last 3 material lines:")
    if lo is not None:
        for i in range(lo, min(hi, len(g["moves"]))):
            print(i, g["fens"][i], g["moves"][i], g["scores"][i], g["mates"][i])
