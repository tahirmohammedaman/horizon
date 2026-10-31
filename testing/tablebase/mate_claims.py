#!/usr/bin/env python3
"""Games where an engine claimed a forced mate and did not win (G16).

    py -3.12 testing/tablebase/mate_claims.py FILE.jsonl.gz...

`mates[i]` is the mover's reported mate distance: positive when it is giving
mate. A claim is a mover reporting mate for itself. Counted per engine:
  claims       games with at least one
  shallow      moves where the claim came at reported depth <= 2
  not won      claiming games that the claimant then failed to win
"""

import collections
import gzip
import json
import os
import sys

print("| file | side | games | games with a claim | shallow claims (moves) | claim, then draw | claim, then loss |")
print("|---|---|---|---|---|---|---|")
total = collections.Counter()
examples = []
for path in sys.argv[1:]:
    source = os.path.basename(path).removesuffix(".jsonl.gz")
    rows: dict = collections.defaultdict(collections.Counter)
    for line in gzip.open(path, "rt", encoding="utf-8"):
        game = json.loads(line)
        if game.get("type") != "game":
            continue
        result = game["result"]
        for offset, name, won, lost in ((0, game["white"], "1-0", "0-1"), (1, game["black"], "0-1", "1-0")):
            row = rows[name]
            row["games"] += 1
            # Plies alternate from the side to move in the first recorded fen.
            first = 0 if game["fens"][0].split()[1] == "w" else 1
            indices = [i for i in range(len(game["moves"])) if (i + first) % 2 == offset]
            claims = [i for i in indices if game["mates"][i] is not None and game["mates"][i] > 0]
            if not claims:
                continue
            row["claims"] += 1
            row["shallow"] += sum(game["depths"][i] <= 2 for i in claims)
            if result == won:
                continue
            kind = "lost" if result == lost else "drawn"
            row[kind] += 1
            examples.append(f"{source}:{game['pair']}:{game['game']} {name} {kind} ({game['reason']}): {len(claims)} claims, "
                            f"first at ply {claims[0]} mate {game['mates'][claims[0]]}, "
                            f"last mate {game['mates'][claims[-1]]} depth {game['depths'][claims[-1]]}")
    for name, row in sorted(rows.items()):
        print(f"| {source} | {name} | {row['games']} | {row['claims']} | {row['shallow']} | {row['drawn']} | {row['lost']} |")
        total.update(row)
print(f"\nTotal: {dict(total)}\n")
print("\n".join(examples))
