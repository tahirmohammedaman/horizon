#!/usr/bin/env bash
# G23: WAC (300) and ERET (111), HorizonClassic and HorizonNN (gen2), at
# 1 s and 5 s a position. Four single-threaded runs at a time (one per
# engine x suite), the 1 s runs first; run on mains, nothing else heavy.
set -u
cd "$(dirname "$0")/../../.."   # the repo root (archived copy; the original ran from data/)
BIN=data/bin/g23_3869e8e
NET=nets/gen2/final.hnn
R=docs/results/raw
LOG=data/g23-epd.log
echo "== $(date -Iseconds) start, $BIN bench $($BIN bench 13 | grep Nodes | tr -s ' '), load $(cut -d' ' -f1-3 /proc/loadavg)" > "$LOG"
for ms in 1000 5000; do
    for suite in wac eret; do
        $BIN epd tests/epd/$suite.epd --movetime $ms --out $R/g23-epd-classic-$suite-$ms.log > /dev/null &
        $BIN epd tests/epd/$suite.epd --movetime $ms --net $NET --out $R/g23-epd-nn-$suite-$ms.log > /dev/null &
    done
    wait
    echo "== $(date -Iseconds) $ms ms done, load $(cut -d' ' -f1-3 /proc/loadavg)" >> "$LOG"
    tail -qn1 $R/g23-epd-*-$ms.log >> "$LOG"
done
