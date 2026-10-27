#!/bin/bash
# gen2 self-play datagen (G11 night job, D44): gen1 plays itself; the WSL side of data/gen2-datagen.ps1. Copy of gen1-datagen.sh.
#
#   gen2-datagen.sh run    [OUT] [TARGET]   # blocks until the run ends
#   gen2-datagen.sh stop   [OUT]            # SIGTERM: games in progress finish
#   gen2-datagen.sh status [OUT]            # exit 0 running, 3 not
#
# OUT defaults to data/gen2 and TARGET to 200M positions. A run counts the
# records already in OUT's shards and makes only the rest, under a new seed
# (the time), so a restart neither replays the same games nor appends to an
# old shard. Log: OUT-datagen.log; sampled games: OUT-games.jsonl.
set -u
cd /mnt/c/Users/tahir/projects/horizon

CMD=${1:-status}
OUT=${2:-data/gen2}
TARGET=${3:-200000000}
BIN=data/bin/g14_1176c5d
NET=${NET:-nets/gen1/final.hnn}  # overridable for a test run
LOG=$OUT-datagen.log
SAMPLES=$OUT-games.jsonl
PIDFILE=$OUT/datagen.pid

records() {
    local n=0 f
    for f in "$OUT"/*.bin; do
        [ -e "$f" ] && n=$((n + $(stat -c %s "$f") / 32))
    done
    echo $n
}

running() {
    [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null
}

case "$CMD" in
run)
    mkdir -p "$OUT"
    if running; then echo "already running (pid $(cat "$PIDFILE"))" >> "$LOG"; exit 1; fi
    have=$(records)
    left=$((TARGET - have))
    if [ "$left" -le 0 ]; then
        echo "== $(date -Is) target reached: $have records in $OUT" >> "$LOG"
        exit 0
    fi
    seed=$(date +%s)
    echo "== $(date -Is) run: $BIN, $NET, seed $seed, $have records present, $left to go" >> "$LOG"
    "$BIN" datagen --net "$NET" --nodes 5000 --threads 14 --positions "$left" --per-game 0 \
        --format packed --opening-plies 8 --opening-plies-max 10 --opening-max-score 150 \
        --sample-games "$SAMPLES" --sample-every 500 --seed "$seed" --out "$OUT" \
        >> "$LOG" 2>&1 &
    pid=$!
    echo $pid > "$PIDFILE"
    # A signal to this script is passed on, so datagen finishes its games.
    trap 'kill -TERM $pid 2>/dev/null' TERM HUP INT
    wait $pid
    code=$?
    while kill -0 $pid 2>/dev/null; do wait $pid; code=$?; done
    rm -f "$PIDFILE"
    echo "== $(date -Is) exit $code, $(records) records in $OUT" >> "$LOG"
    exit $code
    ;;
stop)
    if ! running; then echo "not running"; exit 0; fi
    pid=$(cat "$PIDFILE")
    kill -TERM "$pid"
    for _ in $(seq 120); do kill -0 "$pid" 2>/dev/null || break; sleep 1; done
    if kill -0 "$pid" 2>/dev/null; then echo "pid $pid still running after 120 s"; exit 1; fi
    echo "stopped; $(records) records in $OUT"
    ;;
status)
    if running; then echo "running (pid $(cat "$PIDFILE"))"; else echo "not running"; fi
    echo "$(records) of $TARGET records in $OUT"
    [ -f "$LOG" ] && tail -n 3 "$LOG"
    running || exit 3
    ;;
*)
    echo "usage: $0 run|stop|status [OUT] [TARGET]"
    exit 2
    ;;
esac
