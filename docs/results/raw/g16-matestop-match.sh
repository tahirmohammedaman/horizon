#!/bin/bash
# G16: the diagnostic. HorizonNN gen2 vs HorizonClassic at 50 ms a move, the
# conditions of ledger row 74, with search.cpp's mate stop patched in both
# sides (raw/g16-matestop.patch, data/bin/g16_matestop, bench 3977846).
# Waits for an idle machine first: a timed match shares no cores.
set -u
cd /mnt/c/Users/tahir/projects/horizon
while pgrep -f 'playout.py|stockfish_check.py' > /dev/null; do sleep 5; done
R=/mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g16_matestop
echo "== start $(date -Is), load $(cut -d' ' -f1-3 /proc/loadavg)"
t0=$SECONDS
.venv/bin/python testing/run_match.py $BIN $BIN \
    --option-a EvalFile=$R/nets/gen2/final.hnn --option-a EvalMode=NNUE \
    --option-b EvalMode=Classic --movetime 50 --concurrency 7 --pairs 500 \
    --games data/g16-matestop-games.jsonl --name-a gen2 --name-b Classic \
    > data/g16-matestop.log 2>&1
echo "== end $(date -Is), exit $?, $((SECONDS - t0)) s"
