#!/usr/bin/env python3
"""Turn `run_match.py --games` files into a self-contained replay page.

    testing/export_games.py ENGINE OUT.html --match "20k nodes=data/g6/nodes.jsonl" ...

For each match: the score, the Elo from whole pairs, how the games ended,
and a handful of highlight games picked by rule (the quickest win each way,
the biggest comeback, the longest game, the game where the two engines
disagreed most about the position). The highlights carry every position as a
FEN, the book moves' included, which ENGINE supplies: the page draws boards
and never decides a chess question itself.

`--pick "LABEL=599,7"` replays those games of that match instead of the
highlights (the showcase site's pages). The page opens on a game given in
its address: `page.html#game-599` (the first match holding it) or
`page.html#20k/game-599`, the label in lower case with spaces as dashes.

The template is `testing/match_viewer.html`; the data replaces its
`__MATCH_DATA__` placeholder.
"""

from __future__ import annotations

import argparse
import json
import statistics
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from horizon_testing import Engine  # noqa: E402
from watch_match import MATE_CP, Follower, Game, Match, describe  # noqa: E402

CLAMP = 500  # centipawns; past five pawns both sides already agree it is lost


def load(path: Path) -> Match:
    match = Match()
    for row in Follower(path).poll():
        match.add(row)
    return match


def disagreement(game: Game) -> float:
    """Mean gap between consecutive scores, which come from different
    engines looking at positions one ply apart, in White's view."""
    clamp = [max(-CLAMP, min(CLAMP, e)) for e in game.evals]
    gaps = [abs(a - b) for a, b in zip(clamp, clamp[1:])]
    return statistics.fmean(gaps) if gaps else 0.0


def highlights(match: Match) -> list[tuple[str, str, Game]]:
    """(tag, blurb, game), each game at most once, in a fixed order."""
    hero, rival = match.a, match.b
    games = match.games
    picks: list[tuple[str, str, Game]] = []
    used: set[int] = set()

    def pick(tag: str, blurb: str, pool: list[Game], key, reverse=False) -> None:
        pool = [g for g in pool if g.number not in used]
        if not pool:
            return
        game = (max if reverse else min)(pool, key=key)
        used.add(game.number)
        text = blurb.format(g=game, comeback=f"{game.comeback() / 100:.1f} pawns",
                            dis=disagreement(game) / 100)
        picks.append((tag, text, game))

    hero_wins = [g for g in games if g.winner == hero]
    rival_wins = [g for g in games if g.winner == rival]
    draws = [g for g in games if not g.winner]

    pick(f"Quickest {hero} win", "{g.winner} wins in {g.full_moves} moves by {g.reason}.",
         hero_wins, lambda g: g.full_moves)
    pick(f"Best {rival} win", "{g.winner}'s quickest win of the match, {g.full_moves} moves.",
         rival_wins, lambda g: g.full_moves)
    pick("Biggest comeback", "By its own score the winner was {comeback} down, and won.",
         [g for g in games if g.comeback() >= 150], Game.comeback, reverse=True)
    pick("Two different games", "The engines' scores disagreed most here, by "
         "{dis:.1f} pawns per move on average.", [g for g in games if g.winner],
         disagreement, reverse=True)
    pick(f"Long {hero} grind", "{g.winner}'s longest win: {g.full_moves} moves.",
         hero_wins, lambda g: g.full_moves, reverse=True)
    pick("Longest draw", "{g.full_moves} moves, ended by {g.reason}.",
         draws, lambda g: g.full_moves, reverse=True)
    pick("Sharpest draw", "A draw that swung hardest before it settled.",
         draws, lambda g: max((abs(e) for e in g.evals if abs(e) < MATE_CP), default=0),
         reverse=True)

    return picks


def chosen(match: Match, numbers: list[int]) -> list[tuple[str, str, Game]]:
    """Games picked by number, in the order asked. A number that repeats in
    the file (datagen restarts its count at each start) means its first
    game, the file's order."""
    picks = []
    for n in numbers:
        game = next((g for g in match.games if g.number == n), None)
        if game is None:
            raise SystemExit(f"game {n} is not in the file")
        picks.append((f"Game {n}", f"{game.result}, {game.reason}, {game.full_moves} moves.", game))
    return picks


def full_game(game: Game, tag: str, blurb: str, referee: Engine) -> dict:
    # Positions before every book move, from the engine; then the game's own.
    fens, sans, evals, movers, depths = [], [], [], [], []
    for i, move in enumerate(game.opening):
        fen = referee.status(game.opening[:i]).fen
        fens.append(fen)
        sans.append(describe(move, fen))
        evals.append(None)
        movers.append("book")
        depths.append(0)
    for i, move in enumerate(game.moves):
        fen = game.fens[i]
        fens.append(fen)
        sans.append(describe(move, fen))
        evals.append(max(-MATE_CP, min(MATE_CP, game.evals[i])))
        movers.append(game.white if fen.split()[1] == "w" else game.black)
        depths.append(game.depths[i])
    fens.append(game.final_fen)

    return {
        "number": game.number, "tag": tag, "blurb": blurb,
        "white": game.white, "black": game.black,
        "result": game.result, "reason": game.reason, "moves": game.full_moves,
        "book": len(game.opening),
        "uci": game.opening + game.moves, "san": sans, "fens": fens,
        "evals": evals, "movers": movers, "depths": depths,
    }


def summary(label: str, match: Match) -> dict:
    hero = match.a

    def score(pool: list[Game]) -> dict:
        w = sum(g.winner == hero for g in pool)
        l = sum(g.winner == match.b for g in pool)  # noqa: E741
        return {"w": w, "d": len(pool) - w - l, "l": l}

    elo = match.penta.elo()
    return {
        "label": label, "a": match.a, "b": match.b, "go": match.go,
        "games": len(match.games), "pairs": match.penta.pairs,
        "seconds": round(match.elapsed()),
        "score": score(match.games),
        "asWhite": score([g for g in match.games if g.white == hero]),
        "asBlack": score([g for g in match.games if g.black == hero]),
        "elo": round(elo.estimate, 1) if elo else None,
        "margin": round(elo.margin, 1) if elo else None,
        "penta": match.penta.counts,
        "endings": dict(sorted(match.endings.items(), key=lambda kv: -kv[1])),
        "lengths": [[g.full_moves, 1 if g.winner == hero else -1 if g.winner else 0]
                    for g in match.games],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("engine", help="supplies the book positions; any build of the engine")
    parser.add_argument("out", type=Path)
    parser.add_argument("--match", action="append", required=True, metavar="LABEL=FILE")
    parser.add_argument("--title", default="")
    parser.add_argument("--note", default="", help="one line about how the matches were run")
    parser.add_argument("--pick", action="append", default=[], metavar="LABEL=N,N,...",
                        help="replay these games of LABEL's match instead of the highlights")
    parser.add_argument("--template", type=Path, default=HERE / "match_viewer.html")
    args = parser.parse_args()

    picked = {}
    for spec in args.pick:
        label, numbers = spec.split("=", 1)
        picked[label] = [int(n) for n in numbers.split(",")]

    referee = Engine(args.engine, name="referee")
    data = {"title": args.title, "note": args.note, "matches": []}
    try:
        for spec in args.match:
            label, path = spec.split("=", 1)
            match = load(Path(path))
            entry = summary(label, match)
            games = chosen(match, picked[label]) if label in picked else highlights(match)
            entry["highlights"] = [full_game(g, tag, blurb, referee) for tag, blurb, g in games]
            data["matches"].append(entry)
            print(f"{label}: {entry['games']} games, {len(entry['highlights'])} highlights")
    finally:
        referee.quit()

    payload = json.dumps(data, separators=(",", ":")).replace("</", "<\\/")
    html = args.template.read_text(encoding="utf-8").replace("__MATCH_DATA__", payload)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(html, encoding="utf-8")
    print(f"wrote {args.out} ({len(html) // 1024} KB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
