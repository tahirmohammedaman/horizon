#!/usr/bin/env python3
"""Compare search speed between evaluation modes of one binary.

    testing/nps.py ENGINE --eval-file NET [--depth 13] [--rounds 3]

Searches the bench positions (read from `engine/src/uci/uci.cpp`, so the
list cannot drift from `horizon bench`) to a fixed depth, once per mode per
round, alternating the modes so that a change in background load lands on
both. NPS is the engine's own count: total nodes over total search time, as
reported on the last `info` line of each search.

The two modes search different trees at the same depth, so the node counts
differ; nodes per second is the comparable number. Run it on an idle
machine: anything else running is measured too.
"""

from __future__ import annotations

import argparse
import re
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import Engine  # noqa: E402

REPO = Path(__file__).resolve().parents[1]


def bench_fens() -> list[str]:
    source = (REPO / "engine" / "src" / "uci" / "uci.cpp").read_text()
    block = source[source.index("BENCH_FENS[]") :]
    block = block[: block.index("};")]
    return re.findall(r'"([^"]+)"', block)


def search(engine: Engine, fen: str, depth: int) -> tuple[int, int]:
    """Returns (nodes, milliseconds) for one search from a fresh table."""
    engine.new_game()
    engine.send(f"position fen {fen}")
    engine.send(f"go depth {depth}")

    nodes = ms = 0
    while True:
        line = engine.expect("")
        if line.startswith("info ") and " nodes " in line:
            fields = line.split()
            nodes = int(fields[fields.index("nodes") + 1])
            ms = int(fields[fields.index("time") + 1])
        elif line.startswith("bestmove"):
            return nodes, ms


def measure(engine: Engine, fens: list[str], depth: int) -> tuple[int, int]:
    total_nodes = total_ms = 0
    for fen in fens:
        nodes, ms = search(engine, fen, depth)
        total_nodes += nodes
        total_ms += ms
    return total_nodes, total_ms


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("engine")
    parser.add_argument("--eval-file", required=True, help="absolute path to the .hnn net")
    parser.add_argument("--depth", type=int, default=13)
    parser.add_argument("--rounds", type=int, default=3)
    args = parser.parse_args()

    fens = bench_fens()
    modes = {
        "Classic": Engine(args.engine, name="Classic"),
        "NNUE": Engine(args.engine, name="NNUE",
                       options={"EvalFile": args.eval_file, "EvalMode": "NNUE"}),
    }

    print(f"{args.engine}, {len(fens)} bench positions, depth {args.depth}, "
          f"{args.rounds} rounds\n", flush=True)

    nps: dict[str, list[float]] = {mode: [] for mode in modes}
    for round_ in range(1, args.rounds + 1):
        for mode, engine in modes.items():
            nodes, ms = measure(engine, fens, args.depth)
            nps[mode].append(nodes * 1000 / ms)
            print(f"  round {round_}  {mode:7s}  {nodes:10d} nodes  {ms:6d} ms  "
                  f"{nps[mode][-1] / 1000:8.0f} knps", flush=True)

    for engine in modes.values():
        engine.quit()

    classic = statistics.median(nps["Classic"])
    nnue = statistics.median(nps["NNUE"])
    print(f"\nmedian  Classic {classic / 1000:.0f} knps   NNUE {nnue / 1000:.0f} knps   "
          f"Classic/NNUE = {classic / nnue:.2f}x")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
