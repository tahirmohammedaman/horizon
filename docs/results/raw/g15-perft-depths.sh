#!/usr/bin/env bash
# G15 clip "g15-perft-depths": perft from the start position, depth 1 to 7,
# one line per depth as each finishes. `horizon perft N` prints only when the
# whole count is done, so a single perft 7 films as 11 s of blank screen.
B=${1:-data/bin/g14_1176c5d}
echo "perft from the start position: every legal line, counted ($B)"
echo
for d in 1 2 3 4 5 6 7; do
  "$B" perft "$d" | awk -v d="$d" '/^nodes/ { printf "depth %d  %'"'"'15d positions   %6.2f s\n", d, $2, $4 / 1000 }'
done
echo
echo "published: 20 / 400 / 8,902 / 197,281 / 4,865,609 / 119,060,324 / 3,195,901,860"
