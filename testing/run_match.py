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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import EngineDied, PoolConfig, run_pairs  # noqa: E402
from horizon_testing import cli  # noqa: E402
from horizon_testing.gamelog import GameLog  # noqa: E402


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
    adjudication = cli.adjudication(args)
    openings = cli.openings(args, args.pairs)

    print(f"A = {args.engine_a}" + (f"  {options_a}" if options_a else ""))
    print(f"B = {args.engine_b}" + (f"  {options_b}" if options_b else ""))
    print(f"{args.pairs} pairs, '{go}' per move, {args.concurrency} workers"
          + (", adjudicated" if adjudication else ""))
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

    log = None
    if args.games:
        log = GameLog(args.games, args.name_a, args.name_b, go=go, pairs=args.pairs,
                      adjudicate=bool(adjudication))

    result = run_pairs(
        PoolConfig(
            engine_a=args.engine_a,
            engine_b=args.engine_b,
            go=go,
            referee_path=args.referee,
            options_a=options_a,
            options_b=options_b,
            adjudication=adjudication,
        ),
        openings,
        concurrency=args.concurrency,
        on_pair=progress,
        on_games=log.on_games if log else None,
    )

    if log:
        log.close(result.summary())

    print("\n" + result.summary())

    # A crash or an illegal move is a failure regardless of the score.
    return 0 if result.clean else 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except EngineDied as e:
        # The pool could not run: a worker's engines would not start (a crash,
        # or an OptionRefused) or every worker vanished. Nothing to score.
        print(f"\nFAILED: {e}", file=sys.stderr)
        raise SystemExit(3) from None
