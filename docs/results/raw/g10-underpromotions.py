"""G10: what the underpromotions in gen0's self-play samples look like.

    py -3.12 docs/results/raw/g10-underpromotions.py data/gen1-games.jsonl

For each underpromotion: the piece, whether the opponent then has only a
king, the mover's own score at that move, and how the game ended.
"""
import json
import sys
from collections import Counter

VAL = {"p": 1, "n": 3, "b": 3, "r": 5, "q": 9, "k": 0}
games = [json.loads(x) for x in open(sys.argv[1])]
games = [g for g in games if g["type"] == "game"]
rows = []
for g in games:
    for i, m in enumerate(g["moves"]):
        if len(m) == 5 and m[4] in "nbr":
            board = g["fens"][i].split()[0]
            white_moves = g["fens"][i].split()[1] == "w"
            opp = [c for c in board if c.isalpha() and (c.islower() if white_moves else c.isupper())]
            mine = [c for c in board if c.isalpha() and (c.isupper() if white_moves else c.islower())]
            bare = len(opp) == 1
            lead = sum(VAL[c.lower()] for c in mine) - sum(VAL[c.lower()] for c in opp)
            won = (g["result"] == "1-0") == white_moves and g["result"] != "1/2-1/2"
            rows.append((m[4], bare, lead, g["scores"][i], g["mates"][i], g["reason"], won, g["number"]))
print(f"{len(games)} games, {len(rows)} underpromotions in {len({r[7] for r in rows})} games")
print("piece:", Counter(r[0] for r in rows))
print("opponent has only its king:", sum(r[1] for r in rows))
print("mover already ahead by a rook or more (before promoting):", sum(r[2] >= 5 for r in rows))
print("mover's score: mate found", sum(r[4] is not None for r in rows),
      "| cp score percentiles", sorted(r[3] for r in rows if r[4] is None)[len(rows) // 10 :: max(1, len(rows) // 5)])
print("mover won the game:", sum(r[6] for r in rows), "| game endings:", Counter(r[5] for r in rows))
