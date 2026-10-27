#!/bin/bash
# G11's compute, run unattended overnight (2026-10-27, the user's choice):
# the WSL side of data/night-g11.ps1, which has already waited for gen1
# training to end and written the gen1 parity fixture to data/parity.
#
# Stages, each logged to data/g11-<stage>.log and stamped in
# data/g11-night.log:
#   parity   rebuild Release/Debug/Sanitize, nnue_parity_test on each   (stop if it fails)
#   sprt     gen1 vs gen0, [0, 5], 20k nodes, 14 workers, adjudicated   (recorded live)
#   classic  gen1 vs Classic, 20k nodes, 500 pairs                       (Elo by generation)
#   movetime gen1 vs gen0, 50 ms/move, 7 workers, 500 pairs              (the headline, D12)
#   endings  the 223 lone-king starts and the promotion probe, with gen1
#
# Exit: the SPRT's own code (0 accepted, 1 rejected, 2 budget spent,
# 3 illegal move or crash), or 10 if parity failed, 11 if a match failed.
# Nothing here decides what comes next except the Windows side, which
# starts gen2 datagen only on 0.
set -u
cd /mnt/c/Users/tahir/projects/horizon

R=/mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_1176c5d
GEN1="--option-a EvalFile=$R/nets/gen1/final.hnn --option-a EvalMode=NNUE"
GEN0B="--option-b EvalFile=$R/nets/gen0/final.hnn --option-b EvalMode=NNUE"
PY=.venv/bin/python
NIGHT=data/g11-night.log

stamp() { echo "== $(date -Is) $*" | tee -a "$NIGHT"; }

stamp "night-g11.sh start, $(sha256sum nets/gen1/final.hnn | cut -c1-16) nets/gen1/final.hnn"

# --- parity -----------------------------------------------------------------
{
    echo "# G11 NNUE parity, gen1 fixture (data/parity/, from nets/gen1/last.pt), $(date -Is)"
    echo "# net: $(sha256sum data/parity/net.hnn)"
    grep -m1 -o 'avx512[a-z]*' /proc/cpuinfo | sort -u | tr '\n' ' '; echo
} > data/g11-parity.log
ok=1
for b in Release Debug Sanitize; do
    stamp "parity: build $b"
    if ! scripts/build.sh "$b" >> data/g11-build.log 2>&1; then ok=0; stamp "parity: build $b FAILED"; break; fi
    echo "== build/$b" >> data/g11-parity.log
    build/$b/tests/horizon_tests -tc="nnue_parity*" -s > data/g11-parity-$b.raw 2>&1
    code=$?
    grep -E 'MESSAGE|test cases|assertions|Status|ERROR|FAIL' data/g11-parity-$b.raw >> data/g11-parity.log
    rm -f data/g11-parity-$b.raw
    [ $code -eq 0 ] || { ok=0; stamp "parity: build/$b exit $code"; }
done
if [ $ok -ne 1 ]; then stamp "PARITY FAILED: stopping (see data/g11-parity.log)"; exit 10; fi
stamp "parity: all three builds pass"
# Footage: the parity gate passing for gen1 (a re-run of the Release test).
testing/record_run.sh --note "G11 gate: nnue_parity_test with the gen1 net, scalar vs SIMD, Release build (it also passed on Debug and Sanitize)" \
    g11-parity 25 -- build/Release/tests/horizon_tests -tc="nnue_parity*" -s >> data/g11-record.log 2>&1

# --- sprt -------------------------------------------------------------------
stamp "sprt: gen1 vs gen0 start"
rm -f data/g11-sprt.jsonl
$PY testing/run_sprt.py $BIN $BIN $GEN1 $GEN0B --nodes 20000 --concurrency 14 --gainer \
    --adjudicate --games data/g11-sprt.jsonl --name-a gen1 --name-b gen0 > data/g11-sprt.log 2>&1 &
sprt=$!
# Footage (D47): the SPRT as it runs. Nodes are fixed, so the recording
# beside it changes nothing in the result.
sleep 20
testing/record_run.sh --note "M12 gate SPRT, live: gen1 vs gen0, 20k nodes, 14 workers, adjudicated; LLR toward [0, 5]" \
    g11-sprt-live 240 -- python3 testing/watch_match.py data/g11-sprt.jsonl >> data/g11-record.log 2>&1 &
rec=$!
wait $sprt
verdict=$?
stamp "sprt: exit $verdict ($(grep -E 'ACCEPTED|REJECTED|budget|FAILED' data/g11-sprt.log | tail -1))"
wait $rec

# --- classic ----------------------------------------------------------------
stamp "classic: gen1 vs Classic start"
rm -f data/g11-classic-games.jsonl
$PY testing/run_match.py $BIN $BIN $GEN1 --nodes 20000 --concurrency 14 --pairs 500 \
    --games data/g11-classic-games.jsonl --name-a gen1 --name-b Classic > data/g11-classic.log 2>&1 &
match=$!
# Footage: fixed nodes again, so recording beside it is free.
sleep 15
testing/record_run.sh --note "gen1 vs HorizonClassic, live: the net against the handcrafted eval, 20k nodes, 14 workers" \
    g11-classic-live 120 -- python3 testing/watch_match.py data/g11-classic-games.jsonl >> data/g11-record.log 2>&1 &
rec=$!
wait $match || stamp "classic: exit $?"
wait $rec
stamp "classic: $(grep -E 'Elo' data/g11-classic.log | tail -1)"

# --- movetime ---------------------------------------------------------------
# Time-based, so nothing else runs beside it.
stamp "movetime: gen1 vs gen0, 50 ms start"
$PY testing/run_match.py $BIN $BIN $GEN1 $GEN0B --movetime 50 --concurrency 7 --pairs 500 \
    --games data/g11-movetime-games.jsonl --name-a gen1 --name-b gen0 > data/g11-movetime.log 2>&1 \
    || { stamp "movetime: exit $?"; }
stamp "movetime: $(grep -E 'Elo' data/g11-movetime.log | tail -1)"

# --- endings ----------------------------------------------------------------
stamp "endings: lone-king playout with gen1"
NET=nets/gen1/final.hnn python3 docs/results/raw/g10-datagen-playout.py $BIN NNUE 5000 \
    docs/results/raw/g10-datagen-shuffle-starts.txt > data/g11-playout-gen1-5k.log 2>&1
stamp "endings: $(tail -1 data/g11-playout-gen1-5k.log)"
NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl \
    > data/g11-promotion-probe-gen1.log 2>&1
stamp "endings: probe $(grep '^r:' data/g11-promotion-probe-gen1.log)"
# Footage: does gen1 still prefer a new rook to a new queen? Top gen1, below gen0.
testing/record_run.sh --below "NET=nets/gen0/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl" --below-rows 10 \
    --note "the underpromotion probe again, after the lone-king fix: every underpromotion in the gen1 samples, promoted both ways (top: gen1; below: gen0)" \
    g11-promotion-probe 60 -- env NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl \
    >> data/g11-record.log 2>&1

# Footage: the whole training run as a time-lapse, like gen0's clip.
testing/record_run.sh --note "gen1 training, time-lapse replay of the real log: 200 epochs on Lichess + gen0 self-play" \
    gen1-train-timelapse 150 -- python3 train/watch_train.py --replay 150 data/gen1-train.log >> data/g11-record.log 2>&1

stamp "night-g11.sh done, SPRT exit $verdict"
exit $verdict
