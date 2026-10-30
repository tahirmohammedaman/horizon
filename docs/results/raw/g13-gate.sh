#!/bin/bash
# G13's gate compute (steps 1-4 of the phase), the WSL side. Modelled on
# data/night-g11.sh, which ran G11's gate unattended. The Windows side has
# already archived the training log and GPU record and written the gen2
# parity fixture to data/parity (from nets/gen2/last.pt).
#
# Stages, each logged to data/g13-<stage>.log and stamped in data/g13-gate.log:
#   timelapse  clip: gen2's 200 epochs replayed from the real log
#   parity     rebuild Release/Debug/Sanitize, nnue_parity_test on each   (stop if it fails)
#   sprt       gen2 vs gen1, [0, 5], 20k nodes, 14 workers, adjudicated   (recorded live)
#   classic    gen2 vs Classic, 20k nodes, 500 pairs                       (Elo by generation)
#   movetime   gen2 vs gen1, 50 ms/move, 7 workers, 500 pairs              (the headline, D12)
#   endings    lone-king playout: gen2 at 5k; gen1 and gen2 at 100k (D49);
#              static-eval slope with gen2; the promotion probe with gen2
#
# Exit: the SPRT's own code (0 accepted, 1 rejected, 2 budget spent,
# 3 illegal move or crash), or 10 if parity failed.
set -u
cd /mnt/c/Users/tahir/projects/horizon

R=/mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_1176c5d
GEN2="--option-a EvalFile=$R/nets/gen2/final.hnn --option-a EvalMode=NNUE"
GEN1B="--option-b EvalFile=$R/nets/gen1/final.hnn --option-b EvalMode=NNUE"
PY=.venv/bin/python
LOG=data/g13-gate.log
STARTS=docs/results/raw/g10-datagen-shuffle-starts.txt

stamp() { echo "== $(date -Is) $*" | tee -a "$LOG"; }

stamp "g13-gate.sh start, $(sha256sum nets/gen2/final.hnn | cut -c1-16) nets/gen2/final.hnn"

# --- timelapse --------------------------------------------------------------
testing/record_run.sh --note "gen2 training, time-lapse replay of the real log: 200 epochs on Lichess + gen1 self-play (7 h 53 min in 150 s)" \
    gen2-train-timelapse 150 -- python3 train/watch_train.py --replay 150 data/gen2-train.log >> data/g13-record.log 2>&1
stamp "timelapse: clip done"

# --- parity -----------------------------------------------------------------
{
    echo "# G13 NNUE parity, gen2 fixture (data/parity/, from nets/gen2/last.pt), $(date -Is)"
    echo "# net: $(sha256sum data/parity/net.hnn)"
    grep -m1 -o 'avx512[a-z]*' /proc/cpuinfo | sort -u | tr '\n' ' '; echo
} > data/g13-parity.log
ok=1
for b in Release Debug Sanitize; do
    stamp "parity: build $b"
    if ! scripts/build.sh "$b" >> data/g13-build.log 2>&1; then ok=0; stamp "parity: build $b FAILED"; break; fi
    echo "== build/$b" >> data/g13-parity.log
    build/$b/tests/horizon_tests -tc="nnue_parity*" -s > data/g13-parity-$b.raw 2>&1
    code=$?
    grep -E 'MESSAGE|test cases|assertions|Status|ERROR|FAIL' data/g13-parity-$b.raw >> data/g13-parity.log
    rm -f data/g13-parity-$b.raw
    [ $code -eq 0 ] || { ok=0; stamp "parity: build/$b exit $code"; }
done
if [ $ok -ne 1 ]; then stamp "PARITY FAILED: stopping (see data/g13-parity.log)"; exit 10; fi
stamp "parity: all three builds pass"
testing/record_run.sh --note "G13 gate: nnue_parity_test with the gen2 net, scalar vs SIMD, Release build (it also passed on Debug and Sanitize)" \
    g13-parity 25 -- build/Release/tests/horizon_tests -tc="nnue_parity*" -s >> data/g13-record.log 2>&1

# --- sprt -------------------------------------------------------------------
stamp "sprt: gen2 vs gen1 start"
rm -f data/g13-sprt.jsonl
$PY testing/run_sprt.py $BIN $BIN $GEN2 $GEN1B --nodes 20000 --concurrency 14 --gainer \
    --adjudicate --games data/g13-sprt.jsonl --name-a gen2 --name-b gen1 > data/g13-sprt.log 2>&1 &
sprt=$!
# Fixed nodes, so the recording beside it changes nothing in the result.
sleep 20
testing/record_run.sh --note "M12 gate SPRT, live: gen2 vs gen1, 20k nodes, 14 workers, adjudicated; LLR toward [0, 5]" \
    g13-sprt-live 240 -- python3 testing/watch_match.py data/g13-sprt.jsonl >> data/g13-record.log 2>&1 &
rec=$!
wait $sprt
verdict=$?
stamp "sprt: exit $verdict ($(grep -E 'ACCEPTED|REJECTED|budget|FAILED' data/g13-sprt.log | tail -1))"
wait $rec

# --- classic ----------------------------------------------------------------
stamp "classic: gen2 vs Classic start"
rm -f data/g13-classic-games.jsonl
$PY testing/run_match.py $BIN $BIN $GEN2 --nodes 20000 --concurrency 14 --pairs 500 \
    --games data/g13-classic-games.jsonl --name-a gen2 --name-b Classic > data/g13-classic.log 2>&1 &
match=$!
sleep 15
testing/record_run.sh --note "gen2 vs HorizonClassic, live: the third net against the handcrafted eval, 20k nodes, 14 workers" \
    g13-classic-live 120 -- python3 testing/watch_match.py data/g13-classic-games.jsonl >> data/g13-record.log 2>&1 &
rec=$!
wait $match || stamp "classic: exit $?"
wait $rec
stamp "classic: $(grep -E 'Elo' data/g13-classic.log | tail -1)"

# --- movetime ---------------------------------------------------------------
# Time-based: the clip beside it records the cast only (no video drawn).
stamp "movetime: gen2 vs gen1, 50 ms start"
rm -f data/g13-movetime-games.jsonl
(sleep 30; testing/record_run.sh --no-render --note "the headline match, live: gen2 vs gen1 at 50 ms a move, 7 workers" \
    g13-movetime-live 120 -- python3 testing/watch_match.py data/g13-movetime-games.jsonl) >> data/g13-record.log 2>&1 &
rec=$!
$PY testing/run_match.py $BIN $BIN $GEN2 $GEN1B --movetime 50 --concurrency 7 --pairs 500 \
    --games data/g13-movetime-games.jsonl --name-a gen2 --name-b gen1 > data/g13-movetime.log 2>&1 \
    || { stamp "movetime: exit $?"; }
wait $rec
stamp "movetime: $(grep -E 'Elo' data/g13-movetime.log | tail -1)"

# --- endings ----------------------------------------------------------------
stamp "endings: lone-king playouts (gen2 5k; gen1, gen2 100k in parallel)"
NET=nets/gen2/final.hnn python3 docs/results/raw/g10-datagen-playout.py $BIN NNUE 5000 $STARTS \
    > data/g13-playout-gen2-5k.log 2>&1
stamp "endings: $(tail -1 data/g13-playout-gen2-5k.log)"
NET=nets/gen1/final.hnn python3 docs/results/raw/g10-datagen-playout.py $BIN NNUE 100000 $STARTS \
    > data/g13-playout-gen1-100k.log 2>&1 &
p1=$!
NET=nets/gen2/final.hnn python3 docs/results/raw/g10-datagen-playout.py $BIN NNUE 100000 $STARTS \
    > data/g13-playout-gen2-100k.log 2>&1 &
p2=$!
wait $p1 $p2
stamp "endings: gen1 100k $(tail -1 data/g13-playout-gen1-100k.log)"
stamp "endings: gen2 100k $(tail -1 data/g13-playout-gen2-100k.log)"
bash data/g13-lone-king-slope.sh > data/g13-lone-king-slope.log 2>&1
stamp "endings: slope probe written"
NET=nets/gen2/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen2-games.jsonl \
    > data/g13-promotion-probe-gen2.log 2>&1
stamp "endings: probe $(grep '^r:' data/g13-promotion-probe-gen2.log)"
testing/record_run.sh --below "NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen2-games.jsonl" --below-rows 10 \
    --note "the underpromotion probe on gen1's self-play: every underpromotion, promoted both ways (top: gen2; below: gen1)" \
    g13-promotion-probe 60 -- env NET=nets/gen2/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen2-games.jsonl \
    >> data/g13-record.log 2>&1

# The movetime clip was cast only; draw it now that nothing is timed.
cast=$(ls /mnt/c/Users/tahir/Videos/horizon/*-g13-movetime-live/g13-movetime-live.cast 2>/dev/null | tail -1)
[ -n "$cast" ] && testing/record_run.sh --render "$cast" "${cast%.cast}.mp4" --until 120 >> data/g13-record.log 2>&1

stamp "g13-gate.sh done, SPRT exit $verdict"
exit $verdict
