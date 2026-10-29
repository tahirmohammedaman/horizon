#!/usr/bin/env python3
"""A UCI engine that is deliberately broken, in one chosen way.

    misbehaving_engine.py illegal      always returns a move that is not legal
    misbehaving_engine.py duplicate    sends two bestmove lines for one go
    misbehaving_engine.py crash        exits in the middle of a game
    misbehaving_engine.py honest       answers a2a3 to everything
    misbehaving_engine.py multipv      reports four lines per search, the main one first
    misbehaving_engine.py slow         takes 300 ms over every move, whatever the clock

The harness claims to detect an illegal move, a duplicated bestmove and a
crash. Those claims are the reason to trust "no illegal moves in N games",
and an untested detector is not evidence of anything -- it is just as likely
to be silently disabled as the bug is to be absent. This engine is what makes
those claims testable: each mode reproduces, on demand, a failure that was
found the hard way in a real match.

It knows no chess at all -- it answers a2a3 regardless of the position, which
is legal as White's opening move and almost never afterwards. That is enough
to drive it through the protocol and to reach the failure each mode exists to
produce; it is not enough to play a game, and it is not meant to be.
"""

from __future__ import annotations

import sys
import time

MODE = sys.argv[1] if len(sys.argv) > 1 else "honest"


def say(line: str) -> None:
    print(line, flush=True)


def main() -> int:
    searches = 0

    for raw in sys.stdin:
        command = raw.strip()

        if command == "uci":
            say(f"id name misbehaving-{MODE}")
            say("uciok")
        elif command == "isready":
            say("readyok")
        elif command.startswith(("ucinewgame", "setoption", "position")):
            pass
        elif command.startswith("go"):
            searches += 1

            if MODE == "crash" and searches >= 2:
                return 1

            if MODE == "multipv":
                # What Stockfish prints at a limited strength: the main line
                # first, then weaker alternatives with their own scores.
                for rank, cp in enumerate((37, -120, -250, -400), start=1):
                    say(f"info depth 1 multipv {rank} score cp {cp} nodes 1 pv a2a3")
            else:
                say("info depth 1 score cp 0 nodes 1 pv a2a3")
            if MODE == "slow":
                time.sleep(0.3)
            say("bestmove a1a1" if MODE == "illegal" else "bestmove a2a3")

            if MODE == "duplicate":
                # The signature of the two-threads-on-one-stream bug: the
                # same line again, which the driver reads as the answer to
                # the *next* go.
                say("bestmove a2a3")
        elif command == "status":
            say("status sidetomove white legal 20 check false result none fen (unknown)")
        elif command == "quit":
            return 0

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
