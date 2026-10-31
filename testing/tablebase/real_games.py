#!/usr/bin/env python3
"""Pull out the real games that reached K+R vs K or K+Q vs K (G16).

    py -3.12 testing/tablebase/real_games.py OUT.tsv FILE.jsonl.gz...

Writes id, the game's first recorded fen, its moves (the first three columns
are what `horizon_tablebase grade` reads), then why it ended and who played.
Counting letters in a FEN is the same test as raw/g13-three-piece-count.py.
"""

import gzip
import json
import os
import sys


def reached(fen: str) -> bool:
    pieces = [c.upper() for c in fen.split()[0] if c.isalpha()]
    return len(pieces) == 3 and pieces.count("K") == 2 and ("R" in pieces or "Q" in pieces)


with open(sys.argv[1], "w", encoding="ascii") as out:
    for path in sys.argv[2:]:
        source = os.path.basename(path).removesuffix(".jsonl.gz")
        kept = total = 0
        for line in gzip.open(path, "rt", encoding="utf-8"):
            game = json.loads(line)
            if game.get("type") != "game":
                continue
            total += 1
            if not any(reached(f) for f in game["fens"] + [game["final_fen"]]):
                continue
            kept += 1
            ident = f"{source}:{game['pair']}:{game['game']}"
            out.write(f"{ident}\t{game['fens'][0]}\t{' '.join(game['moves'])}\t{game['reason']}\t{game['white']}\t{game['black']}\n")
        print(f"{source}: {kept} of {total} games reached KRK/KQK")
