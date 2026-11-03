#!/bin/bash
# The site's replay page: every game in docs/showcase/games.md that comes
# from a games file, in one self-contained page, each reachable at
# games.html#<label>/game-N. Run in WSL / the toolbox from anywhere; it needs
# a built engine (the referee that supplies the book positions) and the
# harness venv. The page is tracked, so building the site needs neither.
#
#   site/scripts/make-replays.sh [ENGINE]
set -euo pipefail
cd "$(dirname "$0")/../.."
engine=${1:-data/bin/g16b_548f538}
raw=docs/results/raw
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# label, games file (no extension), the games.md game numbers
specs=(
  "20k|g6-nodes-games|599,7,119"
  "50ms|g6-movetime-games|446,958,299"
  "gen1|g10-gen1-games|83843,69469,20735"
  "g1-20k|g11-classic-games|599"
  "g1-50ms|g11-movetime-games|319"
  "gen2|g12-gen2-games|442256"
  "sprt|g13-sprt-games|859,1339,1340"
  "cmp-50ms|g14-movetime-games|820"
  "cmp-5k|g14-nodes5k-games|352"
  "cmp-clock|g14-clock-games|114"
)

args=()
for spec in "${specs[@]}"; do
  IFS='|' read -r label file numbers <<<"$spec"
  gzip -dc "$raw/$file.jsonl.gz" >"$tmp/$file.jsonl"
  args+=(--match "$label=$tmp/$file.jsonl" --pick "$label=$numbers")
done

.venv/bin/python testing/export_games.py "$engine" docs/showcase/replays/games.html \
  --title "Horizon: the games worth showing" \
  --note "Every game the showcase writes about, from the match and self-play files in docs/results/raw/. The statistics on the left describe each whole file." \
  "${args[@]}"
