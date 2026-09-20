#!/usr/bin/env python3
"""Tune the search's scalar parameters by simultaneous perturbation.

    testing/run_spsa.py build/tune/horizon --iterations 400 --nodes 20000
    testing/run_spsa.py build/tune/horizon --only lmr_base,lmr_divisor
    testing/run_spsa.py build/tune/horizon --iterations 2000 --out data/spsa.json

Needs a build with the parameters exposed:

    HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON

What comes out is a proposal, not a patch. SPSA optimises a noisy objective
over a fixed set of openings and is perfectly capable of overfitting them, so
the tuned values go through an SPRT against the untuned ones like any other
change -- the script prints the command.

Exit status
  0  finished
  1  an engine played an illegal move or crashed
  2  stopped early (Ctrl-C); whatever was reached is still written out
"""

from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import cli  # noqa: E402
from horizon_testing.spsa import (  # noqa: E402
    Schedule,
    Tuner,
    read_parameters,
    smoothed,
)


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("engine", help="a build configured with -DHORIZON_TUNE=ON")

    tc = parser.add_argument_group("time control (pick one)")
    tc.add_argument("--nodes", type=int, help="fixed nodes per move (reproducible)")
    tc.add_argument("--movetime", type=int, help="fixed milliseconds per move")
    tc.add_argument("--depth", type=int, help="fixed depth per move")

    parser.add_argument("--iterations", type=int, default=500)
    parser.add_argument("--pairs-per-iteration", type=int, default=8)
    parser.add_argument("--concurrency", type=int, default=cli.default_concurrency())
    parser.add_argument("--r-end", type=float, default=0.0020, help="learning rate factor")
    parser.add_argument("--seed", type=int, default=0)
    parser.add_argument("--only", help="comma-separated parameter names; default is all")
    parser.add_argument("--book", default=str(cli.DEFAULT_BOOK))
    parser.add_argument("--out", default="data/spsa.json")
    parser.add_argument("--referee", help="defaults to the engine being tuned")
    args = parser.parse_args()

    only = [name.strip() for name in args.only.split(",")] if args.only else None
    parameters = read_parameters(args.engine, only)

    if not parameters:
        print(
            "the engine exposes no tunable parameters.\n"
            "Build one that does:\n"
            "  HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON",
            file=sys.stderr,
        )
        return 1

    defaults = {p.name: int(round(p.value)) for p in parameters}

    # The runners must not disagree about what a time control means, so the
    # go command comes from the same place theirs does.
    class _Args:
        movetime = args.movetime
        depth = args.depth
        nodes = args.nodes

    go = cli.go_command(_Args)

    class _BookArgs:
        no_book = False
        book = args.book
        seed = args.seed
        referee = args.referee
        engine_a = args.engine
        opening_plies = 8

    openings = cli.openings(_BookArgs, max(args.pairs_per_iteration * 64, 1024))

    tuner = Tuner(
        engine=args.engine,
        parameters=parameters,
        schedule=Schedule(iterations=args.iterations, r_end=args.r_end),
        openings=openings,
        go=go,
        concurrency=args.concurrency,
        pairs_per_iteration=args.pairs_per_iteration,
        seed=args.seed,
        referee=args.referee,
    )

    games = args.iterations * args.pairs_per_iteration * 2
    print(f"engine      {args.engine}")
    print(f"parameters  {len(parameters)}: {', '.join(p.name for p in parameters)}")
    print(f"schedule    {args.iterations} iterations x {args.pairs_per_iteration} pairs"
          f"  = {games} games, r_end {args.r_end}")
    print(f"'{go}' per move, {args.concurrency} workers, {len(openings)} openings\n", flush=True)

    Path(args.out).parent.mkdir(parents=True, exist_ok=True)

    status = 0
    started = time.time()

    try:
        for k in range(args.iterations):
            tuner.step(k)

            if (k + 1) % 10 == 0 or k == 0:
                done = k + 1
                rate = (time.time() - started) / done
                remaining = rate * (args.iterations - done)
                print(
                    f"  {done:5d}/{args.iterations}"
                    f"   last-20 score {smoothed(tuner.history):.3f}"
                    f"   {len(tuner.moved(defaults)):3d} moved"
                    f"   eta {remaining / 60:.0f}m",
                    flush=True,
                )

            # Written every iteration, not at the end. A tuning run is hours
            # long and the machine it is on is a laptop.
            tuner.save(args.out, defaults)

    except KeyboardInterrupt:
        print("\nstopped early\n")
        status = 2
    except RuntimeError as exc:
        print(f"\n{exc}\n", file=sys.stderr)
        tuner.save(args.out, defaults)
        return 1

    tuner.save(args.out, defaults)

    moved = tuner.moved(defaults)
    print(f"\n{len(moved)} of {len(parameters)} parameters moved"
          f"   ({(time.time() - started) / 60:.0f} minutes)\n")

    for name, was, now in moved:
        arrow = "+" if now > was else "-"
        print(f"  {name:<32} {was:>6} -> {now:<6}  ({arrow}{abs(now - was)})")

    print(f"\nwritten to {args.out}")
    print("\nNow measure it. SPSA proposes; the SPRT decides:\n")
    print(f"  testing/run_sprt.py {args.engine} {args.engine} \\\n"
          f"      {tuner.setoption_lines()} \\\n"
          f"      --nodes {args.nodes or 20000}")

    # A check on the harness rather than on the tuning. Both sides are
    # perturbed symmetrically, so the mean score belongs at 0.5 however well
    # the run went -- a drift away from it means the pairing is not
    # symmetric, which would be a bug in the measurement.
    #
    # Compared against the noise it actually has, not against a fixed
    # threshold: sixteen games of coin-flipping will sit well away from 0.5
    # and mean nothing, and a warning that fires on every short run is a
    # warning nobody reads.
    games = max(1, sum(i.pairs for i in tuner.history) * 2)
    mean = smoothed(tuner.history, window=len(tuner.history) or 1)
    sigma = 0.5 / (games**0.5)

    if abs(mean - 0.5) > 3 * sigma:
        print(f"\nWARNING: the mean score over {games} games was {mean:.3f}, and the two")
        print(f"sides are perturbed symmetrically, so it belongs at 0.5 +/- {3 * sigma:.3f}.")
        print("That is a bug in the pairing, not a result. Do not trust the tuned values.")

    return status


if __name__ == "__main__":
    raise SystemExit(main())
