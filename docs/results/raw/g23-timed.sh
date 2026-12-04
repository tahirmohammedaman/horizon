#!/usr/bin/env bash
# G23: the time-management fix, timed no-regression match at 60 s + 0.6 s.
# HorizonNN (gen2) with the fix (g23_3869e8e) vs the shipped binary
# (g16b_548f538), 150 pairs of balanced8, adjudicated, concurrency 7, mains.
# Run in WSL from the repo root with nothing else heavy running.
set -u
cd "$(dirname "$0")/../../.."   # the repo root (archived copy; the original ran from data/)
NET=nets/gen2/final.hnn
A=data/bin/g23_3869e8e
B=data/bin/g16b_548f538
OUT=data/g23-timed.jsonl
LOG=data/g23-timed.log
NN="--option-a EvalFile=$NET --option-a EvalMode=NNUE --option-b EvalFile=$NET --option-b EvalMode=NNUE"
echo "== $(date -Iseconds) start; net $(sha256sum $NET | cut -c1-8); A $(sha256sum $A | cut -c1-8) bench $($A bench 13 | grep Nodes); B $(sha256sum $B | cut -c1-8) bench $($B bench 13 | grep Nodes); load $(cut -d' ' -f1-3 /proc/loadavg)" > "$LOG"
(sleep 60; testing/record_run.sh --no-render --note "time-management fix, live: HorizonNN with the fix vs without it, 60 s + 0.6 s (G23)" g23-timed-live 180 -- python3 testing/watch_match.py "$OUT") >> data/g23-timed-clip.log 2>&1 &
# shellcheck disable=SC2086
python3 testing/run_match.py "$A" "$B" --tc 60+0.6 --pairs 150 \
    --concurrency 7 --referee "$A" --seed 2300 --adjudicate \
    --option-a Threads=1 --option-a Hash=64 --option-b Threads=1 --option-b Hash=64 $NN \
    --games "$OUT" --name-a g23 --name-b g16b >> "$LOG" 2>&1
echo "== $(date -Iseconds) end; load $(cut -d' ' -f1-3 /proc/loadavg)" >> "$LOG"
wait
