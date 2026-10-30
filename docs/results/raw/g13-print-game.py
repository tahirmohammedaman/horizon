#!/usr/bin/env python3
"""G13: print one game of a run_match.py / run_sprt.py games file, for checking by hand.

    py -3.12 docs/results/raw/g13-print-game.py FILE GAME

GAME is find_stories.py's number (2 x pair + game + 1). Prints the players, the
book moves, then per full move both plies in long algebraic with the
mover's score (pawns, from its own side), depth and time when recorded.
The rules are not decided here: moves and FENs come from the file, which
the engine wrote.
"""

import gzip
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'testing'))
from watch_match import describe  # noqa: E402

path, want = sys.argv[1], int(sys.argv[2])
opener = gzip.open if path.endswith('.gz') else open
with opener(path, 'rt', encoding='utf-8') as f:
    for line in f:
        g = json.loads(line)
        if g.get('type') != 'game' or 2 * g['pair'] + g['game'] + 1 != want:
            continue
        print(f"game {want}: {g['white']} (White) vs {g['black']} (Black), {g['result']} by {g['reason']}")
        print('book:', ' '.join(g['opening']))
        ms = g.get('ms') or [None] * len(g['moves'])
        for i, (mv, fen) in enumerate(zip(g['moves'], g['fens'])):
            side, num = fen.split()[1], fen.split()[5]
            sc, mate = g['scores'][i], g['mates'][i]
            score = f'#{mate}' if mate is not None else (f'{sc / 100:+.2f}' if sc is not None else '?')
            t = f' {ms[i]}ms' if ms[i] is not None else ''
            print(f"{num}{'.' if side == 'w' else '...'} {describe(mv, fen):10} {score:>7} d{g['depths'][i]}{t}")
        print('final:', g['final_fen'])
        break
