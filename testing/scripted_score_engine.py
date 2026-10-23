#!/usr/bin/env python3
"""A real engine whose reported score is replaced by a scripted one.

    scripted_score_engine.py ENGINE cp:1200     every score is +1200 cp
    scripted_score_engine.py ENGINE mate:3      every score is mate in 3
    scripted_score_engine.py ENGINE none        no score at all

The moves are the real engine's, so games are legal and reach the positions
a real game would; only what the engine *says* about them is fixed. That is
what adjudication reads, so these make its rules testable on demand: two
engines that agree one side is winning, two that disagree, two that call
everything level. A sibling of `misbehaving_engine.py`, which breaks the
protocol instead.
"""

from __future__ import annotations

import re
import subprocess
import sys
import threading

ENGINE, MODE = sys.argv[1], sys.argv[2]
SCORE = re.compile(r" score (?:cp|mate) -?\d+(?: (?:lowerbound|upperbound))?")


def replacement() -> str:
    if MODE == "none":
        return ""
    kind, value = MODE.split(":")
    return f" score {kind} {int(value)}"


def main() -> int:
    child = subprocess.Popen([ENGINE], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             text=True, bufsize=1)
    score = replacement()

    def relay() -> None:
        for line in child.stdout:
            if line.startswith("info "):
                line = SCORE.sub(score, line)
            sys.stdout.write(line)
            sys.stdout.flush()

    reader = threading.Thread(target=relay, daemon=True)
    reader.start()

    for line in sys.stdin:
        child.stdin.write(line)
        child.stdin.flush()
        if line.strip() == "quit":
            break

    child.stdin.close()
    code = child.wait()
    reader.join(timeout=5)
    return code


if __name__ == "__main__":
    raise SystemExit(main())
