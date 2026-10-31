#!/bin/bash
# G16b: why was row 81 about 0.8 ply shallower than row 74? Same 50 ms match,
# 100 pairs each, stock then patched then stock, so a drifting machine shows up.
set -u
cd /mnt/c/Users/tahir/projects/horizon
R=/mnt/c/Users/tahir/projects/horizon
while pgrep -f 'g16b-gates.sh|horizon_tests' > /dev/null; do sleep 2; done
sleep 5
one() {
    echo "== $1 $(date -Is) load $(cut -d' ' -f1-3 /proc/loadavg) MHz $(awk '/MHz/{s+=$4;n++}END{printf "%.0f",s/n}' /proc/cpuinfo)"
    .venv/bin/python testing/run_match.py $2 $2 \
        --option-a EvalFile=$R/nets/gen2/final.hnn --option-a EvalMode=NNUE \
        --option-b EvalMode=Classic --movetime 50 --concurrency 7 --pairs 100 \
        --games data/g16b-probe-$1.jsonl --name-a gen2 --name-b Classic \
        > data/g16b-probe-$1.log 2>&1
    tail -6 data/g16b-probe-$1.log | grep -E 'Elo\(|games \(' | cut -c1-120
    gzip -kf data/g16b-probe-$1.jsonl
}
one stock1 data/bin/g14_1176c5d
one patched data/bin/g16_matestop
one stock2 data/bin/g14_1176c5d
echo "== bench, both, idle"
for b in data/bin/g14_1176c5d data/bin/g16_matestop; do $b bench 13 | tail -2 | tr '\n' ' '; echo " [$b]"; done
echo "== done $(date -Is)"
