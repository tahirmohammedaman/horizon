#!/usr/bin/env python3
"""Run a match between two engine binaries.

    testing/run_match.py ENGINE_A ENGINE_B [--pairs N] [--nodes N | --movetime MS]

Each opening is played twice with colours reversed, and every move is checked
against a referee engine before it is played, so an illegal move or a crash is
reported rather than silently scored.

    testing/run_match.py build/Release/horizon /path/to/old/horizon --pairs 400
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import play_match  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine_a")
    parser.add_argument("engine_b")
    parser.add_argument("--pairs", type=int, default=100, help="openings; games = 2 x this")
    parser.add_argument("--nodes", type=int, help="fixed nodes per move (reproducible)")
    parser.add_argument("--movetime", type=int, help="fixed milliseconds per move")
    parser.add_argument("--seed", type=int, default=0)
    parser.add_argument("--opening-plies", type=int, default=6)
    parser.add_argument(
        "--referee",
        help="engine used for legality and terminal state; defaults to engine A",
    )
    parser.add_argument(
        "--option-a",
        action="append",
        default=[],
        metavar="NAME=VALUE",
        help="UCI option for engine A; repeatable",
    )
    parser.add_argument(
        "--option-b",
        action="append",
        default=[],
        metavar="NAME=VALUE",
        help="UCI option for engine B; repeatable",
    )
    args = parser.parse_args()

    if args.movetime:
        go = f"go movetime {args.movetime}"
    else:
        go = f"go nodes {args.nodes or 20000}"

    def parse_options(pairs):
        out = {}
        for pair in pairs:
            name, _, value = pair.partition("=")
            out[name] = value
        return out

    options_a = parse_options(args.option_a)
    options_b = parse_options(args.option_b)

    print(f"A = {args.engine_a}" + (f"  {options_a}" if options_a else ""))
    print(f"B = {args.engine_b}" + (f"  {options_b}" if options_b else ""))
    print(f"{args.pairs} paired openings, '{go}' per move\n", flush=True)

    def progress(done: int, total: int, result) -> None:
        if done % 10:
            return
        print(
            f"  {result.games:5d} games   A +{result.wins} ={result.draws} -{result.losses}"
            f"   {result.seconds:.0f}s",
            flush=True,
        )

    result = play_match(
        args.engine_a,
        args.engine_b,
        pairs=args.pairs,
        go=go,
        seed=args.seed,
        opening_plies=args.opening_plies,
        referee_path=args.referee,
        options_a=options_a,
        options_b=options_b,
        on_progress=progress,
    )

    print("\n" + result.summary())

    # A crash or an illegal move is a failure regardless of the score.
    return 1 if (result.crashes or result.illegal) else 0


if __name__ == "__main__":
    raise SystemExit(main())
