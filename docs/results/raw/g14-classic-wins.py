#!/usr/bin/env python3
"""G14: Classic's wins against gen2, and whether the book walked a king first.

    py -3.12 docs/results/raw/g14-classic-wins.py FILE.jsonl[.gz] ...

Game numbers are find_stories.py's (2 x pair + game + 1). A "king walk" is a
king move in the 8 book plies that isn't castling (g13-book-kingwalks.log's
test).
"""
import gzip
import json
import sys

CASTLE = {"e1g1", "e1c1", "e8g8", "e8c8"}

for path in sys.argv[1:]:
    opener = gzip.open if path.endswith(".gz") else open
    wins = walks = 0
    lines = []
    with opener(path, "rt", encoding="utf-8") as f:
        for line in f:
            g = json.loads(line)
            if g.get("type") != "game":
                continue
            won = (g["result"] == "1-0" and g["white"] == "Classic") or \
                  (g["result"] == "0-1" and g["black"] == "Classic")
            if not won:
                continue
            wins += 1
            # Replay the book's king squares by side: plies alternate from White.
            kings = {0: "e1", 1: "e8"}
            walked = []
            for i, m in enumerate(g["opening"]):
                side = i % 2
                if m[:2] == kings[side] and m not in CASTLE:
                    walked.append("White" if side == 0 else "Black")
                    kings[side] = m[2:4]
            loser = "Black" if g["white"] == "Classic" else "White"
            if loser in walked:
                walks += 1
            lines.append(f"  game {2 * g['pair'] + g['game'] + 1:4d} Classic {'White' if g['white'] == 'Classic' else 'Black'}, "
                         f"{len(g['moves']) // 2 + 4} moves, {g['reason']}; book {' '.join(g['opening'])}; "
                         f"king walked in book: {', '.join(walked) or 'none'}")
    print(f"{path}: Classic won {wins}; in {walks} of them gen2's own king had walked in the book")
    print("\n".join(lines))
