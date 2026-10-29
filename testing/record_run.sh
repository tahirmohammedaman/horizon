#!/usr/bin/env bash
# Record a run as video material for the showcase (D47): headless, in real
# time, rendered in the house style. Nothing is captured from the screen,
# so it can't be covered, locked or interrupted.
#
# Usage:
#   testing/record_run.sh [options] NAME SECONDS -- COMMAND [ARGS...]
#   testing/record_run.sh --render CAST OUT.mp4 [--until SECONDS]
#
#   testing/record_run.sh --note "gen1 self-play, live" gen1-selfplay 180 -- \
#       python3 testing/watch_match.py data/gen1-games.jsonl
#   testing/record_run.sh --below "tail -n 7 -f data/gen1-datagen.log" \
#       --note "all 14 cores busy" gen1-htop 120 -- htop
#
# Options:
#   --note TEXT        what is on screen, for the recordings index
#   --below CMD        a strip under COMMAND running CMD (a log tail), via tmux
#   --below-rows N     its height (default 8)
#   --size COLSxROWS   the terminal (default 140x34; the video is 2560x1440)
#   --no-render        keep the cast and the index row, draw no video now: for
#                      clips taken beside a timed match, where rendering would
#                      take CPU from the engines. Draw it later with --render.
#
# COMMAND runs from the repo root for SECONDS and is then stopped. It writes:
#   $HORIZON_MEDIA_DIR/<date>-NAME/NAME.mp4 and NAME.cast   (not in git)
#   docs/showcase/recordings/<date>-NAME.cast.gz            (tracked: the source)
#   a row in docs/showcase/recordings.md
# HORIZON_MEDIA_DIR defaults to the Windows Videos folder under WSL and to
# ~/Videos/horizon elsewhere. A tracked .cast.gz can be drawn again at any
# time with --render.
#
# Needs (Fedora): asciinema tmux python3-pyte python3-pillow
# jetbrains-mono-fonts-all dejavu-sans-mono-fonts, and an ffmpeg. Fedora's
# ffmpeg-free has no libx264, so under WSL the Windows ffmpeg (winget
# Gyan.FFmpeg) is used when there is one, and OpenH264 at a high bitrate
# otherwise.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONTAINER="${HORIZON_TOOLBOX:-horizon}"

# Silverblue: the tools live in the toolbox.
if command -v toolbox >/dev/null 2>&1 && [ ! -e /run/.containerenv ]; then
    exec toolbox run -c "$CONTAINER" "$ROOT/testing/record_run.sh" "$@"
fi

is_wsl() { grep -qi microsoft /proc/version 2>/dev/null; }

media_dir() {
    if [ -n "${HORIZON_MEDIA_DIR:-}" ]; then echo "$HORIZON_MEDIA_DIR"; return; fi
    if is_wsl; then
        local profile
        profile="$(cd /mnt/c && cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null | tr -d '\r')"
        echo "$(wslpath "$profile")/Videos/horizon"
    else
        echo "$HOME/Videos/horizon"
    fi
}

# encode FRAMEDIR OUT.mp4: the concat list render_cast.py wrote, to H.264.
encode() {
    local frames="$1" out="$2" win
    local x264=(-c:v libx264 -preset slow -crf 16 -tune stillimage)
    if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libx264; then
        ffmpeg -hide_banner -loglevel error -y -f concat -safe 0 -i "$frames/frames.txt" \
            -vf fps=30 "${x264[@]}" -pix_fmt yuv420p -movflags +faststart "$out"
        return
    fi
    if is_wsl; then
        win="$(command -v ffmpeg.exe 2>/dev/null || true)"
        [ -n "$win" ] || win="$(ls /mnt/c/Users/*/AppData/Local/Microsoft/WinGet/Packages/Gyan.FFmpeg*/*/bin/ffmpeg.exe 2>/dev/null | head -n 1 || true)"
        if [ -n "$win" ]; then
            "$win" -hide_banner -loglevel error -y -f concat -safe 0 -i "$(wslpath -w "$frames/frames.txt")" \
                -vf fps=30 "${x264[@]}" -pix_fmt yuv420p -movflags +faststart "$(wslpath -w "$out")"
            return
        fi
    fi
    echo "record_run: no libx264 found; using OpenH264 at 16 Mb/s" >&2
    ffmpeg -hide_banner -loglevel error -y -f concat -safe 0 -i "$frames/frames.txt" \
        -vf fps=30 -c:v libopenh264 -b:v 16M -pix_fmt yuv420p -movflags +faststart "$out"
}

# render CAST OUT.mp4 [render_cast.py options]
render() {
    local cast="$1" out="$2"; shift 2
    local frames
    frames="$(dirname "$out")/.frames-$(basename "$out" .mp4)"
    rm -rf "$frames"
    python3 "$ROOT/testing/render_cast.py" "$cast" "$frames" "$@" | tee "$frames.log"
    encode "$frames" "$out"
    LENGTH_S="$(awk '{printf "%d", $3 + 0.5}' "$frames.log")"
    rm -f "$frames.log"
    rm -rf "$frames"
}

if [ "${1:-}" = "--render" ]; then
    shift
    [ $# -ge 2 ] || { sed -n '2,30p' "$0"; exit 2; }
    render "$@"
    exit 0
fi

NOTE="" BELOW="" BELOW_ROWS=8 SIZE=140x34 NO_RENDER=""
while [ $# -gt 0 ]; do
    case "$1" in
        --note) NOTE="$2"; shift 2 ;;
        --below) BELOW="$2"; shift 2 ;;
        --below-rows) BELOW_ROWS="$2"; shift 2 ;;
        --size) SIZE="$2"; shift 2 ;;
        --no-render) NO_RENDER=1; shift ;;
        -h|--help) sed -n '2,30p' "$0"; exit 0 ;;
        *) break ;;
    esac
done
[ $# -ge 4 ] && [ "$3" = "--" ] || { sed -n '2,30p' "$0"; exit 2; }
NAME="$1" SECONDS_="$2"; shift 3
COLS="${SIZE%x*}" ROWS="${SIZE#*x}"

STAMP="$(date +%F)"
OUTDIR="$(media_dir)/$STAMP-$NAME"
mkdir -p "$OUTDIR" "$ROOT/docs/showcase/recordings"
CAST="$OUTDIR/$NAME.cast"
CMD="$(printf '%q ' "$@")"

# What runs inside the recorded terminal. With --below, tmux on its own
# socket draws COMMAND above and the strip below; the server is killed when
# time is up, and a pane that ends sooner stays on screen until then (else
# tmux closes it and the other pane takes its place: g11-promotion-probe).
# Otherwise `timeout` stops COMMAND.
INNER="$(mktemp)"
trap 'rm -f "$INNER"' EXIT
if [ -n "$BELOW" ]; then
    SOCK="hzrec-$$"
    cat > "$INNER" <<EOF
cd $(printf '%q' "$ROOT")
T="tmux -L $SOCK -f /dev/null"
\$T new-session -d -x $COLS -y $ROWS $(printf '%q' "$CMD")
\$T set -g status off
\$T set -g remain-on-exit on
\$T set -g remain-on-exit-format ''
\$T split-window -v -l $BELOW_ROWS $(printf '%q' "$BELOW")
(sleep $SECONDS_; \$T kill-server) &
\$T attach
EOF
else
    cat > "$INNER" <<EOF
cd $(printf '%q' "$ROOT")
timeout $SECONDS_ $CMD
EOF
fi

echo "record_run: recording $NAME for ${SECONDS_}s ($SIZE) -> $OUTDIR"
asciinema rec --headless --window-size "$SIZE" --overwrite -c "bash $INNER" "$CAST" >/dev/null 2>&1 || true
[ -s "$CAST" ] || { echo "record_run: nothing was recorded" >&2; exit 1; }

# Stop at SECONDS: drops tmux's "[server exited]" and the shell's goodbye.
if [ -n "$NO_RENDER" ]; then
    LENGTH_S="$SECONDS_"
else
    render "$CAST" "$OUTDIR/$NAME.mp4" --until "$SECONDS_"
fi

gzip -9 -c "$CAST" > "$ROOT/docs/showcase/recordings/$STAMP-$NAME.cast.gz"
LEN="$((LENGTH_S / 60)):$(printf '%02d' $((LENGTH_S % 60)))"
WHAT="${NOTE:-(describe me)}"
[ -z "$NO_RENDER" ] || WHAT="$WHAT (not yet rendered: --render with --until $SECONDS_)"
CMD="${CMD% }"
[ -z "$BELOW" ] || CMD="$CMD; below: $BELOW"
printf '| %s | `%s` | %s | %s | `%s` |\n' "$STAMP" "$NAME" "$LEN" "$WHAT" "${CMD//|/\\|}" \
    >> "$ROOT/docs/showcase/recordings.md"
[ -n "$NO_RENDER" ] && echo "record_run: $CAST (no video yet)" || echo "record_run: $OUTDIR/$NAME.mp4"
echo "record_run: docs/showcase/recordings/$STAMP-$NAME.cast.gz, and a row in docs/showcase/recordings.md"
