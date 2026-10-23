#!/usr/bin/env python3
"""Run a fixed-length match between two engine binaries.

    testing/run_match.py ENGINE_A ENGINE_B --pairs 500 [--nodes N | --movetime MS]

Every opening is played twice with colours reversed and scored as a pair, and
every move is checked against a referee engine before it is played, so an
illegal move or a crash is reported rather than silently scored.

Use this when the question is "how much stronger is A than B?". When the
question is "is A stronger than B at all?", `run_sprt.py` answers it with
far fewer games.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import PoolConfig, run_pairs  # noqa: E402
from horizon_testing import cli  # noqa: E402


def write_line(out, row: dict) -> None:
    out.write(json.dumps(row) + "\n")
    out.flush()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_common_arguments(parser)
    parser.add_argument("--pairs", type=int, default=100, help="openings; games = 2 x this")
    parser.add_argument("--games", type=Path,
                        help="write every game to this file as JSON lines, as it finishes")
    parser.add_argument("--name-a", default="A", help="label for engine A in --games")
    parser.add_argument("--name-b", default="B", help="label for engine B in --games")
    args = parser.parse_args()

    go = cli.go_command(args)
    options_a = cli.parse_options(args.option_a)
    options_b = cli.parse_options(args.option_b)
    openings = cli.openings(args, args.pairs)

    print(f"A = {args.engine_a}" + (f"  {options_a}" if options_a else ""))
    print(f"B = {args.engine_b}" + (f"  {options_b}" if options_b else ""))
    print(f"{args.pairs} pairs, '{go}' per move, {args.concurrency} workers")
    print(f"book: {'random walks' if args.no_book else args.book}\n", flush=True)

    def progress(done: int, total: int, result) -> None:
        if done % 20:
            return
        elo = result.elo
        print(
            f"  {result.games:6d} games   {100 * result.penta.score:5.1f}%"
            f"   {str(elo) if elo else '':>28}   {result.seconds:5.0f}s",
            flush=True,
        )

    games_out = None
    on_games = None
    if args.games:
        args.games.parent.mkdir(parents=True, exist_ok=True)
        games_out = args.games.open("w", encoding="utf-8")
        names = {"A": args.name_a, "B": args.name_b}
        header = {"type": "match", "a": args.name_a, "b": args.name_b, "go": go,
                  "pairs": args.pairs, "started": time.time()}
        write_line(games_out, header)

        def on_games(index: int, pair) -> None:
            # One line per game, flushed at once, so the file can be followed
            # while the match runs (`testing/watch_match.py`).
            for game, record in enumerate(pair.records):
                write_line(games_out, {
                    "type": "game",
                    "pair": index,
                    "game": game,
                    "white": names[record.white],
                    "black": names[record.black],
                    "opening": record.opening,
                    "moves": [p.move for p in record.plies],
                    "fens": [p.fen for p in record.plies],
                    "scores": [p.score for p in record.plies],
                    "mates": [p.mate for p in record.plies],
                    "depths": [p.depth for p in record.plies],
                    "result": record.result,
                    "reason": record.reason,
                    "final_fen": record.final_fen,
                    "time": time.time(),
                })

    result = run_pairs(
        PoolConfig(
            engine_a=args.engine_a,
            engine_b=args.engine_b,
            go=go,
            referee_path=args.referee,
            options_a=options_a,
            options_b=options_b,
        ),
        openings,
        concurrency=args.concurrency,
        on_pair=progress,
        on_games=on_games,
    )

    if games_out:
        write_line(games_out, {"type": "end", "summary": result.summary(), "time": time.time()})
        games_out.close()

    print("\n" + result.summary())

    # A crash or an illegal move is a failure regardless of the score.
    return 0 if result.clean else 1


if __name__ == "__main__":
    raise SystemExit(main())
