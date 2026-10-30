#!/usr/bin/env bash
# G13 rating anchor (D50): HorizonClassic and HorizonNN against Stockfish 19
# at fixed UCI_Elo, so both have a rating on a public scale (CCRL Blitz).
# Run in WSL from the repo root, ONLY on the user's go, with nothing else
# heavy running (the games are timed, so a busy CPU changes the result).
#
#   bash data/g13-anchor.sh scout  NET                  # ~15 min: where is each engine?
#   bash data/g13-anchor.sh anchor NET "C1 C2" "N1 N2"  # ~3 h: the measurement
#   bash data/g13-anchor.sh render                      # draw the clips afterwards
#
# NET is the best net after the gate (nets/gen2/final.hnn if gen2 passed).
# C1 C2 / N1 N2 are the two UCI_Elo levels to anchor Classic / the net
# against: the scout's estimate -150 and +150, capped at 3190. Every game goes
# to data/g13-anchor/, every stage is stamped in data/g13-anchor.log.
set -u
cd /mnt/c/Users/tahir/projects/horizon

BIN=data/bin/g14_1176c5d
SF=data/stockfish/stockfish/stockfish-linux-x86-64-universal
OUT=data/g13-anchor
LOG=data/g13-anchor.log
mkdir -p "$OUT"
stamp() { echo "== $(date -Iseconds) $*" | tee -a "$LOG"; }

# match NAME ENGINE_OPTIONS LEVEL TC PAIRS SEED
match() {
    local name="$1" opts="$2" level="$3" tc="$4" pairs="$5" seed="$6"
    local file="$OUT/$name-sf$level-${tc/+/_}.jsonl"
    stamp "start $name vs sf$level, tc $tc, $pairs pairs, seed $seed"
    # shellcheck disable=SC2086
    python3 testing/run_match.py "$BIN" "$SF" --tc "$tc" --pairs "$pairs" \
        --concurrency 7 --referee "$BIN" --seed "$seed" --adjudicate \
        --option-a Threads=1 --option-a Hash=64 $opts \
        --option-b Threads=1 --option-b Hash=64 \
        --option-b UCI_LimitStrength=true --option-b UCI_Elo="$level" \
        --games "$file" --name-a "$name" --name-b "sf$level" \
        > "${file%.jsonl}.log" 2>&1
    stamp "end $name vs sf$level: $(grep -E '^A \+' "${file%.jsonl}.log")"
}

# clip NAME SECONDS FILE NOTE: the live viewer, cast only (no CPU spent
# drawing). It starts 30 s after the match it watches, once the file exists.
clip() {
    (sleep 30; testing/record_run.sh --no-render --note "$4" "$1" "$2" -- \
        python3 testing/watch_match.py "$3") >> "$LOG" 2>&1 &
}

# nn_opts NET: the engine options for HorizonNN, in NN. EvalFile must come
# before EvalMode: the engine refuses EvalMode NNUE while no net is loaded
# and stays on Classic (G13's first scout lost its NN half to this; see
# data/g13-option-order.log). Then check the engine really evaluates with
# the net, and stop if it doesn't.
nn_opts() {
    local net
    net="$(realpath "$1")"
    NN="--option-a EvalFile=$net --option-a EvalMode=NNUE"
    if ! printf 'uci\nsetoption name EvalFile value %s\nsetoption name EvalMode value NNUE\nisready\nquit\n' "$net" \
            | "$BIN" 2>&1 | grep -q 'info string eval NNUE net'; then
        stamp "ABORT: $BIN does not evaluate with $net under these options"
        exit 3
    fi
}

# scout_nn: the four NN scout levels from $seed on, then the scout rating.
scout_nn() {
    clip g13-scout-gen2-sf3190 120 "$OUT/nn-sf3190-10_0.1.jsonl" \
        "rating scout, live: HorizonNN (gen2) vs Stockfish 19 at its strongest limited setting (UCI_Elo 3190), 10 s + 0.1 s"
    for level in 3190 3100 2800 2500; do
        match nn "$NN" "$level" 10+0.1 20 $((seed++))
    done
    wait
    python3 testing/anchor_rating.py "$OUT"/*-10_0.1.jsonl | tee "$OUT/scout-rating.txt"
    stamp "scout done"
}

case "${1:-}" in
scout)
    NET="$2"
    nn_opts "$NET"
    stamp "scout, net $NET ($(sha256sum "$NET" | cut -c1-8)), Stockfish $($SF <<< 'uci' | head -1)"
    seed=1300
    for level in 2200 2500 2800 3100; do
        match classic "" "$level" 10+0.1 20 $((seed++))
    done
    scout_nn
    ;;
scout-nn)
    # The scout's NN half alone (G13: the first run sent EvalMode before
    # EvalFile and played Classic; its files are in $OUT/invalid-mode-first/).
    # Same seeds as that run, so the openings are the same.
    NET="$2"
    nn_opts "$NET"
    stamp "scout-nn, net $NET ($(sha256sum "$NET" | cut -c1-8))"
    seed=1304
    scout_nn
    ;;
anchor)
    NET="$2" CLASSIC_LEVELS="$3" NN_LEVELS="$4"
    nn_opts "$NET"
    stamp "anchor, net $NET ($(sha256sum "$NET" | cut -c1-8)), Classic at $CLASSIC_LEVELS, NN at $NN_LEVELS"
    seed=1400
    first=1
    for level in $NN_LEVELS; do
        if [ $first = 1 ]; then
            clip g13-anchor-nn-live 180 "$OUT/nn-sf$level-60_0.6.jsonl" \
                "rating anchor, live: HorizonNN vs Stockfish 19 at UCI_Elo $level, 60 s + 0.6 s a game"
            first=0
        fi
        match nn "$NN" "$level" 60+0.6 75 $((seed++))
    done
    for level in $CLASSIC_LEVELS; do
        match classic "" "$level" 60+0.6 75 $((seed++))
    done
    wait
    python3 testing/anchor_rating.py "$OUT"/*-60_0.6.jsonl | tee "$OUT/anchor-rating.txt"
    stamp "anchor done"
    ;;
render)
    # After the matches: draw the clips this script recorded (casts are in
    # the media folder; the lengths are the ones passed to clip above).
    MEDIA=/mnt/c/Users/tahir/Videos/horizon
    for pair in g13-scout-nn-sf3190:120 g13-scout-gen2-sf3190:120 g13-anchor-nn-live:180; do
        name="${pair%:*}" secs="${pair#*:}"
        cast=$(ls "$MEDIA"/*-"$name"/"$name".cast 2>/dev/null | tail -1)
        [ -n "$cast" ] || continue
        stamp "render $cast (${secs}s)"
        testing/record_run.sh --render "$cast" "${cast%.cast}.mp4" --until "$secs"
    done
    stamp "render done; drop '(not yet rendered...)' from those rows in recordings.md"
    ;;
*)
    sed -n '2,15p' "$0"; exit 2 ;;
esac
