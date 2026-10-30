#!/bin/bash
# G14: the Classic vs NN comparison (SPEC §10, D12), the WSL side.
# HorizonNN = data/bin/g14_1176c5d + nets/gen2/final.hnn; HorizonClassic =
# the same binary in its default eval. 500 pairs from balanced8 each, played
# out (not adjudicated), as rows 47/48/58.
#
#   bash data/g14-compare.sh [STAGE...]     default: all, in this order
#
# Stages, each logged to data/g14-<stage>.log with games in
# data/g14-<stage>-games.jsonl, stamped in data/g14-compare.log:
#   movetime   equal wall clock, 50 ms a move, 7 workers   (the headline; live clip, cast only)
#   clock      equal wall clock, 10 s + 0.1 s, 7 workers   (the anchor scout's clock)
#   nodes5k    equal nodes, 5k, 14 workers
#   nodes100k  equal nodes, 100k, 14 workers                (live clip)
#   depth6 depth8 depth10   equal depth, 14 workers         (a labelled diagnostic)
#
# The timed stages run first, on an idle machine, at 7 workers (half the
# threads), so a busy core can't change who wins.
set -u
cd /mnt/c/Users/tahir/projects/horizon

R=/mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_1176c5d
NN="--option-a EvalFile=$R/nets/gen2/final.hnn --option-a EvalMode=NNUE"
CL="--option-b EvalMode=Classic"
PY=.venv/bin/python
LOG=data/g14-compare.log

stamp() { echo "== $(date -Is) $*" | tee -a "$LOG"; }

# match STAGE CONCURRENCY TC-ARGS...
match() {
    local stage="$1" conc="$2"; shift 2
    rm -f "data/g14-$stage-games.jsonl"
    stamp "$stage: gen2 vs Classic, $*, $conc workers, 500 pairs"
    local t0=$SECONDS
    $PY testing/run_match.py $BIN $BIN $NN $CL "$@" --concurrency "$conc" --pairs 500 \
        --games "data/g14-$stage-games.jsonl" --name-a gen2 --name-b Classic \
        > "data/g14-$stage.log" 2>&1
    local code=$?
    stamp "$stage: exit $code, $((SECONDS - t0)) s, $(grep -E 'Elo' "data/g14-$stage.log" | tail -1)"
}

# clip NAME SECONDS FILE NOTE [--no-render]: watch a games file once it exists.
clip() {
    (sleep 30; testing/record_run.sh ${5:-} --note "$4" "$1" "$2" -- \
        python3 testing/watch_match.py "$3") >> data/g14-record.log 2>&1 &
}

stages=("$@")
[ ${#stages[@]} -eq 0 ] && stages=(movetime clock nodes5k nodes100k depth6 depth8 depth10)

stamp "g14-compare.sh start: ${stages[*]}; net $(sha256sum nets/gen2/final.hnn | cut -c1-16); load $(cut -d' ' -f1-3 /proc/loadavg)"

for s in "${stages[@]}"; do
    case "$s" in
    movetime)
        clip g14-movetime-live 120 data/g14-movetime-games.jsonl \
            "the headline, live: HorizonNN (gen2) vs HorizonClassic at equal time, 50 ms a move, 7 workers" --no-render
        match movetime 7 --movetime 50
        wait ;;
    clock)     match clock 7 --tc 10+0.1 ;;
    nodes5k)   match nodes5k 14 --nodes 5000 ;;
    nodes100k)
        clip g14-nodes100k-live 120 data/g14-nodes100k-games.jsonl \
            "HorizonNN (gen2) vs HorizonClassic at equal nodes, 100k a move, 14 workers"
        match nodes100k 14 --nodes 100000
        wait ;;
    depth6)    match depth6 14 --depth 6 ;;
    depth8)    match depth8 14 --depth 8 ;;
    depth10)   match depth10 14 --depth 10 ;;
    *) stamp "unknown stage $s" ;;
    esac
done

stamp "g14-compare.sh done"
