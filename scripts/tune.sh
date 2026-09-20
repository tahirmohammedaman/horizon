#!/usr/bin/env bash
# The M9 tuning pipeline, end to end.
#
#   scripts/tune.sh data          # self-play positions   (~40 min)
#   scripts/tune.sh fit           # fit the tables        (~5 min)
#   scripts/tune.sh apply         # write them into the headers
#   scripts/tune.sh measure       # SPRT the result against the current build
#   scripts/tune.sh spsa          # walk the scalars      (hours; run overnight)
#
# Nothing here commits anything. A fitted table is a patch and goes in when
# it passes a test (D34) -- `measure` is that test, and it is the only step
# whose answer counts.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

DATA="${HORIZON_DATA:-data/quiet.epd}"
FIT="${HORIZON_FIT:-data/tuned.h}"
THREADS="${HORIZON_THREADS:-$(( $(nproc) - 2 ))}"
NODES="${HORIZON_TUNE_NODES:-20000}"

TEXEL_BIN="build/texel/horizon"
TUNE_BIN="build/tune/horizon"
BASE_BIN="data/bin/base"

need() {
    if [[ ! -x "$1" ]]; then
        echo "missing $1" >&2
        echo "  $2" >&2
        exit 1
    fi
}

case "${1:-}" in

data)
    need "$TEXEL_BIN" "HORIZON_BUILD_DIR=texel scripts/build.sh Release -DHORIZON_TEXEL=ON"
    mkdir -p "$(dirname "$DATA")"

    # Many games, few positions from each. Positions from one game share a
    # label and are strongly correlated, so eighty of them are closer to one
    # observation than to eighty -- and nine hundred parameters overfit that
    # in a hurry (D33).
    exec "$TEXEL_BIN" datagen \
        --games "${HORIZON_GAMES:-60000}" \
        --nodes "${HORIZON_DATAGEN_NODES:-4000}" \
        --per-game 12 \
        --threads "$THREADS" \
        --book testing/books/balanced8.book \
        --seed "${HORIZON_SEED:-424242}" \
        --out "$DATA"
    ;;

fit)
    need "$TEXEL_BIN" "HORIZON_BUILD_DIR=texel scripts/build.sh Release -DHORIZON_TEXEL=ON"
    [[ -s "$DATA" ]] || { echo "no data at $DATA; run: scripts/tune.sh data" >&2; exit 1; }

    # --verify first, every time. It is cheap, and the thing it checks --
    # that the evaluation really is linear in these weights -- is the
    # assumption the whole method rests on (D32).
    exec "$TEXEL_BIN" texel \
        --data "$DATA" \
        --verify 300 \
        --epochs "${HORIZON_EPOCHS:-400}" \
        --lambda "${HORIZON_LAMBDA:-0.5}" \
        --threads "$THREADS" \
        --out "$FIT"
    ;;

apply)
    [[ -s "$FIT" ]] || { echo "no fit at $FIT; run: scripts/tune.sh fit" >&2; exit 1; }
    scripts/apply_weights.py "$FIT"
    echo
    echo "Now: scripts/build.sh Release && scripts/tune.sh measure"
    ;;

measure)
    need "build/Release/horizon" "scripts/build.sh Release"
    [[ -x "$BASE_BIN" ]] || {
        echo "no baseline at $BASE_BIN." >&2
        echo "  Before applying a fit: cp build/Release/horizon $BASE_BIN" >&2
        exit 1
    }

    # Copied, not run in place. Rebuilding a binary that a match is playing
    # kills the running processes and looks exactly like an engine crash.
    mkdir -p data/bin
    cp build/Release/horizon data/bin/candidate

    echo "A point estimate first, then the gate."
    testing/run_match.py data/bin/candidate "$BASE_BIN" --pairs 300 --nodes "$NODES"

    echo
    echo "The M9 gate: is it worth more than the 100 Elo the roadmap asks for?"
    testing/run_sprt.py data/bin/candidate "$BASE_BIN" \
        --nodes "$NODES" --elo0 100 --elo1 150
    ;;

spsa)
    need "$TUNE_BIN" "HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON"
    mkdir -p data/bin
    cp "$TUNE_BIN" data/bin/tune

    # Hours, not minutes: SPSA needs tens of thousands of games before the
    # noise averages out. Checkpointed every iteration, so Ctrl-C keeps
    # whatever it reached.
    exec testing/run_spsa.py data/bin/tune \
        --iterations "${HORIZON_SPSA_ITERATIONS:-4000}" \
        --pairs-per-iteration 6 \
        --concurrency "$THREADS" \
        --nodes "$NODES" \
        --out data/spsa.json
    ;;

*)
    sed -n '2,12p' "$0" | sed 's|^# \{0,1\}||'
    exit 2
    ;;
esac
