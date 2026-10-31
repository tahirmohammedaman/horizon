#!/bin/bash
# G16b: rows 74 and 75 on the fixed engine (data/bin/g16b_548f538 + gen2 vs the
# same binary in Classic), same commands as data/g14-compare.sh. Row 81 ran
# about 0.8 ply shallower than row 74, cause not recorded, so a sampler logs
# the load and clock speed through both matches.
set -u
cd /mnt/c/Users/tahir/projects/horizon
R=/mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g16b_548f538
NN="--option-a EvalFile=$R/nets/gen2/final.hnn --option-a EvalMode=NNUE"
CL="--option-b EvalMode=Classic"
( while :; do
    echo "$(date +%H:%M:%S) load $(cut -d' ' -f1-3 /proc/loadavg) MHz $(awk '/MHz/{s+=$4;n++}END{printf "%.0f",s/n}' /proc/cpuinfo) top $(ps -eo pcpu,comm --sort=-pcpu --no-headers | head -3 | tr -s ' ' | tr '\n' ';')"
    sleep 30
  done ) > data/g16b-machine.log 2>&1 &
SAMPLER=$!
trap 'kill $SAMPLER' EXIT
match() {
    stage=$1; shift
    echo "== $stage start $(date -Is), load $(cut -d' ' -f1-3 /proc/loadavg)"
    t0=$SECONDS
    .venv/bin/python testing/run_match.py $BIN $BIN $NN $CL "$@" --concurrency 7 --pairs 500 \
        --games data/g16b-$stage-games.jsonl --name-a gen2 --name-b Classic \
        > data/g16b-$stage.log 2>&1
    echo "== $stage end $(date -Is), exit $?, $((SECONDS - t0)) s"
}
$BIN bench 13 | tail -2 | tr '\n' ' '; echo
match movetime --movetime 50
match clock --tc 10+0.1
echo "== all done $(date -Is)"
