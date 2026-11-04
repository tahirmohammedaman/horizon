#!/usr/bin/env bash
# The clips for the site (R6): every row of docs/showcase/recordings.md, from
# its 2560x1440 master (testing/record_run.sh, D47) to a web-size mp4 and a
# poster of its last frame in site/public/media/ (gitignored), where
# src/lib/clips.ts looks for them:
#
#   public/media/<name>.mp4   1920x1080 H.264, CRF 24, +faststart, no audio
#   public/media/<name>.jpg   the last frame with anything on it (several
#                             clips end on their result), and <name>-960.jpg
#
# Usage:  site/scripts/encode-clips.sh [--force] [NAME...]
#
# It skips a clip whose mp4 and poster are newer than its master, so clips
# recorded later (G18-G21) are one re-run. Cloudflare Pages takes at most
# 25 MiB a file: a clip over it is encoded again at CRF +2 until it fits,
# never cut. A row with no master is listed at the end, and the site shows
# it as its description and source cast.
#
# Runs from Git Bash (the Windows ffmpeg, winget Gyan.FFmpeg), from WSL (the
# same ffmpeg.exe, since Fedora's ffmpeg-free has no libx264), or on Linux
# with an ffmpeg that has libx264. The masters are in HORIZON_MEDIA_DIR,
# which defaults to the Windows Videos folder (Git Bash, WSL) or
# ~/Videos/horizon.
set -euo pipefail
export MSYS_NO_PATHCONV=1

SITE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROOT="$(cd "$SITE/.." && pwd)"
OUT="$SITE/public/media"
INDEX="$ROOT/docs/showcase/recordings.md"
CRF0="${CRF:-24}"
LIMIT=$((25 * 1024 * 1024))

FORCE=0
ONLY=()
for a in "$@"; do
    case "$a" in
        --force) FORCE=1 ;;
        -h|--help) sed -n '2,23p' "$0"; exit 0 ;;
        *) ONLY+=("$a") ;;
    esac
done

is_wsl() { grep -qi microsoft /proc/version 2>/dev/null; }
is_msys() { case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) return 0 ;; *) return 1 ;; esac; }

media_dir() {
    if [ -n "${HORIZON_MEDIA_DIR:-}" ]; then echo "$HORIZON_MEDIA_DIR"; return; fi
    if is_msys; then echo "$(cygpath -u "$USERPROFILE")/Videos/horizon"; return; fi
    if is_wsl; then
        local profile
        profile="$(cd /mnt/c && cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null | tr -d '\r')"
        echo "$(wslpath "$profile")/Videos/horizon"
        return
    fi
    echo "$HOME/Videos/horizon"
}

# The ffmpeg, and how to hand it a path: a Windows ffmpeg wants C:/... paths.
FFMPEG=""
TOWIN=""
if is_msys; then
    FFMPEG="$(command -v ffmpeg 2>/dev/null || true)"
    [ -n "$FFMPEG" ] || FFMPEG="$(ls "$(cygpath -u "$LOCALAPPDATA")"/Microsoft/WinGet/Packages/Gyan.FFmpeg*/*/bin/ffmpeg.exe 2>/dev/null | head -n 1 || true)"
    TOWIN="cygpath -m"
elif command -v ffmpeg >/dev/null 2>&1 && ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libx264; then
    FFMPEG="ffmpeg"
elif is_wsl; then
    FFMPEG="$(command -v ffmpeg.exe 2>/dev/null || true)"
    [ -n "$FFMPEG" ] || FFMPEG="$(ls /mnt/c/Users/*/AppData/Local/Microsoft/WinGet/Packages/Gyan.FFmpeg*/*/bin/ffmpeg.exe 2>/dev/null | head -n 1 || true)"
    TOWIN="wslpath -m"
fi
if [ -z "$FFMPEG" ] || ! "$FFMPEG" -hide_banner -encoders 2>/dev/null | grep -q libx264; then
    echo "encode-clips: no ffmpeg with libx264 (on Windows: winget install Gyan.FFmpeg)" >&2
    exit 2
fi
p() { if [ -n "$TOWIN" ]; then $TOWIN "$1"; else echo "$1"; fi; }

MEDIA="$(media_dir)"
[ -d "$MEDIA" ] || { echo "encode-clips: no masters folder $MEDIA (set HORIZON_MEDIA_DIR)" >&2; exit 2; }
mkdir -p "$OUT"

# Two early clips were filmed before record_run.sh named files after the clip.
master_of() {
    local name="$1" m=""
    case "$name" in
        gen1-selfplay-viewer) m="$(ls "$MEDIA"/*-gen1-datagen/clip1-selfplay-viewer.mp4 2>/dev/null | head -n 1 || true)" ;;
        gen1-htop-datagen) m="$(ls "$MEDIA"/*-gen1-datagen/clip2-htop-datagen.mp4 2>/dev/null | head -n 1 || true)" ;;
    esac
    [ -n "$m" ] || m="$(ls "$MEDIA"/*-"$name"/"$name".mp4 2>/dev/null | head -n 1 || true)"
    echo "$m"
}

mapfile -t NAMES < <(grep -E '^\| 20[0-9]{2}-[0-9]{2}-[0-9]{2} \|' "$INDEX" | awk -F' [|] ' '{gsub(/`/, "", $2); print $2}')
if [ "${#ONLY[@]}" -gt 0 ]; then NAMES=("${ONLY[@]}"); fi

size_of() { stat -c %s "$1"; }
mb() { awk -v b="$1" 'BEGIN { printf "%.2f", b / 1048576 }'; }

encoded=0; skipped=0; total=0; missing=()
start=$(date +%s)
printf '%-28s %4s %9s %9s %8s %6s\n' clip crf "mp4 MiB" "jpg KiB" "len s" "enc s"
for name in "${NAMES[@]}"; do
    master="$(master_of "$name")"
    if [ -z "$master" ]; then missing+=("$name"); continue; fi
    mp4="$OUT/$name.mp4"; jpg="$OUT/$name.jpg"
    small="$OUT/$name-960.jpg"
    if [ "$FORCE" = 0 ] && [ "$mp4" -nt "$master" ] && [ "$jpg" -nt "$master" ] && [ "$small" -nt "$master" ]; then
        skipped=$((skipped + 1)); total=$((total + $(size_of "$mp4") + $(size_of "$jpg") + $(size_of "$small"))); continue
    fi
    t0=$(date +%s)
    crf="$CRF0"
    while :; do
        "$FFMPEG" -hide_banner -loglevel error -y -i "$(p "$master")" -an \
            -vf "scale=1920:1080:flags=lanczos" -c:v libx264 -preset slow -crf "$crf" \
            -tune stillimage -pix_fmt yuv420p -movflags +faststart "$(p "$mp4.part.mp4")"
        [ "$(size_of "$mp4.part.mp4")" -gt "$LIMIT" ] || break
        echo "  $name: $(mb "$(size_of "$mp4.part.mp4")") MiB at CRF $crf is over 25 MiB; again at CRF $((crf + 2))"
        crf=$((crf + 2))
    done
    mv -f "$mp4.part.mp4" "$mp4"
    # The still: the last frame with anything on it. A program that clears
    # the screen as it exits (the g16 clips) leaves an empty final frame, so
    # take the last one whose brightest pixel is more than the background.
    at="$("$FFMPEG" -hide_banner -loglevel error -i "$(p "$master")" \
        -vf "scale=320:-1,signalstats,metadata=print:key=lavfi.signalstats.YMAX:file=-" -f null - \
        | tr -d '\r' | awk '/pts_time/ { split($3, a, ":"); t = a[2] } /YMAX=/ { split($0, b, "="); if (b[2] + 0 > 100) last = t } END { print last + 0 }')"
    # Seeking straight to that frame can land past the end, so decode the
    # second up to it and keep overwriting one image: the last one stays.
    from="$(awk -v t="$at" 'BEGIN { s = t - 1; if (s < 0) s = 0; printf "%.3f", s }')"
    upto="$(awk -v t="$at" -v s="$from" 'BEGIN { printf "%.3f", t - s + 0.016 }')"
    for w in 1920 960; do
        still="$jpg"; [ "$w" = 960 ] && still="$small"
        rm -f "$still"
        "$FFMPEG" -hide_banner -loglevel error -y -ss "$from" -i "$(p "$master")" -t "$upto" \
            -vf "scale=$w:-2:flags=lanczos" -update 1 -q:v 3 "$(p "$still")"
        [ -s "$still" ] || { echo "encode-clips: no still for $name" >&2; exit 1; }
    done
    len="$("${FFMPEG%ffmpeg*}ffprobe${FFMPEG##*ffmpeg}" -v error -show_entries format=duration -of csv=p=0 "$(p "$mp4")" | tr -d '\r')"
    printf '%-28s %4s %9s %9s %8.1f %6s\n' "$name" "$crf" "$(mb "$(size_of "$mp4")")" \
        "$(awk -v b="$(size_of "$jpg")" 'BEGIN { printf "%.0f", b / 1024 }')" "$len" "$(($(date +%s) - t0))"
    encoded=$((encoded + 1)); total=$((total + $(size_of "$mp4") + $(size_of "$jpg") + $(size_of "$small")))
done
echo "encoded $encoded, skipped $skipped (already up to date), $(mb "$total") MiB in public/media, $(($(date +%s) - start)) s"
if [ "${#missing[@]}" -gt 0 ]; then
    echo "no master for ${#missing[@]}: ${missing[*]}"
fi
over=$(find "$OUT" -name '*.mp4' -size +"$LIMIT"c | wc -l)
[ "$over" = 0 ] || { echo "encode-clips: $over file(s) over 25 MiB" >&2; exit 1; }
