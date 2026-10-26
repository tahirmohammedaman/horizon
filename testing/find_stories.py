#!/usr/bin/env python3
"""Find the games worth telling stories about, for the showcase (D46).

    testing/find_stories.py data/gen1-games.jsonl docs/results/raw/g6-nodes-games.jsonl.gz

Reads `run_match.py --games` / `run_sprt.py --games` / `datagen
--sample-games` files (plain or gzipped) and prints, as Markdown, the
candidate moments a reader would enjoy: `export_games.py`'s highlights (the
quickest win, the biggest comeback, the longest grind, the game the engines
disagreed about), and, from the recorded moves and FENs:

- **underpromotions**: a pawn promoted to a knight, bishop or rook;
- **believed sacrifices**: the eventual winner stayed three pawns or more
  behind on material for at least four of its own moves, while its own
  score said it was winning (not yet a mate score);
- **collapses**: the eventual loser's own score had it winning by five
  pawns or more;
- **unusual mates**: checkmate by a pawn move (not a promotion), a king
  move, castling, or an underpromotion.

Each section is ranked, best story first: knights before rooks among
underpromotions, the longest and deepest sacrifice, the most confident
loser.

It decides no chess question (D21): every fact here is read off the
referee's FENs or the move strings. Each line names the file and game
number, so `export_games.py` can draw the game for the site later.
"""

from __future__ import annotations

import argparse
import gzip
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from export_games import highlights  # noqa: E402
from watch_match import MATE_CP, Game, Match  # noqa: E402

VALUES = {"p": 1, "n": 3, "b": 3, "r": 5, "q": 9, "k": 0}
NAMES = {"p": "pawn", "n": "knight", "b": "bishop", "r": "rook", "q": "queen", "k": "king"}


def load(path: Path) -> Match:
    opener = gzip.open if path.suffix == ".gz" else open
    match = Match()
    with opener(path, "rt", encoding="utf-8") as f:
        for line in f:
            if line.strip():
                match.add(json.loads(line))
    return match


def material(fen: str) -> int:
    """White's material minus Black's, in pawns, from the placement field."""
    total = 0
    for ch in fen.split()[0]:
        if ch.lower() in VALUES:
            total += VALUES[ch.lower()] * (1 if ch.isupper() else -1)
    return total


def piece_on(fen: str, square: str) -> str:
    """The piece letter on `square` ('e4'), or '' if empty."""
    rows = fen.split()[0].split("/")
    row = rows[8 - int(square[1])]
    file = ord(square[0]) - ord("a")
    col = 0
    for ch in row:
        if ch.isdigit():
            col += int(ch)
        else:
            if col == file:
                return ch
            col += 1
    return ""


def own_view(game: Game, side: str) -> list[tuple[int, int]]:
    """(ply index, score) for every move `side` ('w'/'b') made, in its own view."""
    out = []
    for i, (fen, cp) in enumerate(zip(game.fens, game.evals)):
        if fen.split()[1] == side:
            out.append((i, cp if side == "w" else -cp))
    return out


def movetext(game: Game, i: int) -> str:
    """'23. ' or '23... ' for the move at game ply i (opening included)."""
    ply = len(game.opening) + i
    return f"{ply // 2 + 1}{'.' if ply % 2 == 0 else '...'}"


RANK = {"n": 0, "b": 1, "r": 2}


def underpromotions(game: Game) -> tuple[float, str] | None:
    hits = [(i, m) for i, m in enumerate(game.moves) if len(m) == 5 and m[4] in "nbr"]
    if not hits:
        return None
    text = "; ".join(f"{movetext(game, i)} {m} promotes to a {NAMES[m[4]]}" for i, m in hits)
    return -min(RANK[m[4]] for _, m in hits), text


SACRIFICE_MOVES = 4  # own moves the deficit must last: a trade in progress is not a sacrifice


def believed_sacrifice(game: Game) -> tuple[float, str] | None:
    """The longest stretch the winner played a material deficit of three or
    more while its own score said winning (>= +1, not yet mate)."""
    if not game.winner:
        return None
    side = "w" if game.result == "1-0" else "b"
    sign = 1 if side == "w" else -1
    best, run = None, []
    for i, cp in own_view(game, side) + [(None, None)]:
        down = -sign * material(game.fens[i]) if i is not None else 0
        if i is not None and down >= 3 and 100 <= cp < MATE_CP:
            run.append((i, down, cp))
            continue
        if len(run) >= SACRIFICE_MOVES:
            key = (len(run), max(d for _, d, _ in run))
            if best is None or key > best[0]:
                best = (key, run)
        run = []
    if best is None:
        return None
    (length, deepest), run = best
    first, last = run[0], run[-1]
    return (length * deepest,
            f"from {movetext(game, first[0])} to {movetext(game, last[0])} ({length} moves) "
            f"the winner was up to {deepest} pawns of material down, its own score "
            f"{first[2] / 100:+.1f} → {last[2] / 100:+.1f}")


def collapse(game: Game) -> tuple[float, str] | None:
    if not game.winner:
        return None
    loser = "b" if game.result == "1-0" else "w"
    best = max(own_view(game, loser), key=lambda x: x[1], default=None)
    if best is None or best[1] < 500:
        return None
    i, cp = best
    shown = "a forced mate" if cp >= MATE_CP else f"{cp / 100:+.1f}"
    return cp, f"the loser's own score reached {shown} at {movetext(game, i)}, and it lost"


def unusual_mate(game: Game) -> tuple[float, str] | None:
    if game.reason != "checkmate" or not game.moves:
        return None
    move, fen = game.moves[-1], game.fens[-1]
    piece = piece_on(fen, move[:2]).lower()
    if piece == "k" and move[:2] in ("e1", "e8") and move[2] in "cg" and move[3] in "18":
        return 3, f"mate by castling ({move})"
    if len(move) == 5 and move[4] in "nbr":
        return 2, f"mate by underpromotion to a {NAMES[move[4]]} ({move})"
    if piece == "k":
        return 2, f"mate by a king move ({move}): a discovered check"
    if piece == "p" and len(move) == 4:
        return 1, f"mate by a pawn move ({move})"
    return None


def report(path: Path) -> str:
    match = load(path)
    games = match.games
    out = [f"## `{path.as_posix()}`", "",
           f"{len(games)} games, {match.a} vs {match.b}, `{match.go}`. "
           f"Endings: {dict(sorted(match.endings.items(), key=lambda x: -x[1]))}", ""]

    out.append("### Highlights (as on the replay page)")
    for tag, blurb, game in highlights(match):
        out.append(f"- **{tag}**: game {game.number}, {game.white}–{game.black} "
                   f"{game.result}, {game.full_moves} moves. {blurb}")
    out.append("")

    sections = [
        ("Underpromotions", underpromotions),
        ("Believed sacrifices", believed_sacrifice),
        ("Collapses", collapse),
        ("Unusual mates", unusual_mate),
    ]
    for title, find in sections:
        hits = [(g, find(g)) for g in games]
        hits = sorted(((g, hit) for g, hit in hits if hit), key=lambda x: -x[1][0])
        out.append(f"### {title} ({len(hits)})")
        for g, (_, text) in hits[:12]:
            out.append(f"- game {g.number}, {g.white}–{g.black} {g.result} "
                       f"({g.reason}, {g.full_moves} moves): {text}")
        if len(hits) > 12:
            out.append(f"- … and {len(hits) - 12} more")
        out.append("")
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", type=Path, nargs="+")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    for path in args.files:
        print(report(path))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
