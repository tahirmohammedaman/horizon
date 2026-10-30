#!/usr/bin/env python3
"""Run a sequential probability ratio test between two engine binaries.

    testing/run_sprt.py ENGINE_A ENGINE_B --nodes 20000
    testing/run_sprt.py ENGINE_A ENGINE_B --movetime 100 --simplification
    testing/run_sprt.py ENGINE_A ENGINE_A --option-a NullMove=0 --nodes 20000
    testing/run_sprt.py ENGINE_A ENGINE_B --nodes 20000 --games data/x.jsonl --name-a new --name-b old

The test asks "is A stronger than B?" and stops as soon as it can answer,
which for a clearly good or clearly bad patch is a small fraction of the
games a fixed-length match would need.

Bounds. `--gainer` (the default) tests [0, 5]: the null is that the patch
gains nothing, and passing means it is probably worth at least a few Elo.
`--simplification` tests [-3, 1]: the null is that the patch loses 3 Elo, and
passing means it is near enough to neutral to be worth taking for the simpler
code.

Exit status
  0  accepted -- the patch passed
  1  rejected -- the patch failed
  2  no decision within the game budget
  3  an engine played an illegal move or crashed; the score is not the point
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import EngineDied, Pentanomial, PoolConfig, Sprt, run_pairs  # noqa: E402
from horizon_testing import cli  # noqa: E402
from horizon_testing.gamelog import GameLog  # noqa: E402


def bar(status, width: int = 30) -> str:
    """The LLR as a line between the two bounds, with a marker where it is."""
    span = status.upper - status.lower
    at = int(round((status.llr - status.lower) / span * (width - 1)))
    at = min(max(at, 0), width - 1)
    cells = ["-"] * width
    cells[(width - 1) // 2] = "."
    cells[at] = "#"
    return "[" + "".join(cells) + "]"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_common_arguments(parser)

    bounds = parser.add_mutually_exclusive_group()
    bounds.add_argument("--gainer", action="store_true", help="bounds [0, 5] (default)")
    bounds.add_argument("--simplification", action="store_true", help="bounds [-3, 1]")

    parser.add_argument("--elo0", type=float, help="override the null hypothesis")
    parser.add_argument("--elo1", type=float, help="override the alternative")
    parser.add_argument("--alpha", type=float, default=0.05)
    parser.add_argument("--beta", type=float, default=0.05)
    parser.add_argument("--max-pairs", type=int, default=20000, help="game budget; games = 2 x this")
    parser.add_argument("--games", type=Path,
                        help="write every game to this file as JSON lines, as it finishes "
                        "(testing/watch_match.py follows it)")
    parser.add_argument("--name-a", default="A", help="label for engine A in --games")
    parser.add_argument("--name-b", default="B", help="label for engine B in --games")
    args = parser.parse_args()

    if args.simplification:
        elo0, elo1 = -3.0, 1.0
    else:
        elo0, elo1 = 0.0, 5.0
    if args.elo0 is not None:
        elo0 = args.elo0
    if args.elo1 is not None:
        elo1 = args.elo1

    sprt = Sprt(elo0=elo0, elo1=elo1, alpha=args.alpha, beta=args.beta)
    go = cli.go_command(args)
    options_a = cli.parse_options(args.option_a)
    options_b = cli.parse_options(args.option_b)
    adjudication = cli.adjudication(args)
    openings = cli.openings(args, args.max_pairs)

    print(f"A = {args.engine_a}" + (f"  {options_a}" if options_a else ""))
    print(f"B = {args.engine_b}" + (f"  {options_b}" if options_b else ""))
    print(f"{sprt}")
    print(f"'{go}' per move, {args.concurrency} workers, budget {2 * args.max_pairs} games"
          + (", adjudicated" if adjudication else ""))
    print(f"book: {'random walks' if args.no_book else args.book}\n", flush=True)

    # The live status, recomputed after every pair and shared with the
    # reporter so that the progress line and the stopping rule can never
    # disagree about where the test stands.
    state = {"status": sprt.status(Pentanomial())}

    def report(result) -> None:
        status = state["status"]
        elo = result.elo
        print(
            f"  {result.games:6d} games   LLR {status.llr:+6.2f} {bar(status)}"
            f"   {str(elo) if elo else 'no spread':>28}   {result.seconds:5.0f}s",
            flush=True,
        )

    def progress(done: int, total: int, result) -> None:
        if done % 25 == 0:
            report(result)

    def should_stop(result) -> bool:
        # Recomputed every pair: the whole point of a sequential test is to
        # stop at the first moment it is entitled to.
        state["status"] = sprt.status(result.penta)
        if result.crashes:
            return True
        return state["status"].decided

    # `pairs` 0: a sequential test has a budget, not a length, so the viewer
    # shows the LLR instead of a progress bar and an ETA.
    log = None
    if args.games:
        log = GameLog(args.games, args.name_a, args.name_b, go=go, pairs=0,
                      adjudicate=bool(adjudication),
                      sprt={"elo0": elo0, "elo1": elo1, "alpha": args.alpha, "beta": args.beta})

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
        should_stop=should_stop,
        on_games=log.on_games if log else None,
    )

    status = state["status"]
    if log:
        log.close(result.summary(), verdict=status.verdict, llr=status.llr)
    report(result)
    print("\n" + result.summary())
    print(f"LLR {status.llr:+.2f} against bounds [{status.lower:.2f}, {status.upper:.2f}]")

    if not result.clean:
        print("\nFAILED: an engine played an illegal move or crashed.")
        return 3

    verdict = {
        "accepted": f"ACCEPTED -- A is stronger than B by more than {sprt.elo0:g} Elo",
        "rejected": f"REJECTED -- A does not gain more than {sprt.elo0:g} Elo over B",
        "continue": "NO DECISION within the game budget",
    }[status.verdict]
    print(verdict)

    return {"accepted": 0, "rejected": 1, "continue": 2}[status.verdict]


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except EngineDied as e:
        # The pool could not run: a worker's engines would not start (a crash,
        # or an OptionRefused) or every worker vanished. Nothing to score.
        print(f"\nFAILED: {e}", file=sys.stderr)
        raise SystemExit(3) from None
