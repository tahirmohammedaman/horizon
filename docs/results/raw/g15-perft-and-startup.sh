#!/usr/bin/env bash
# G15 (2026-10-30): how long the rules check and the startup take today, for
# the stories "Counting to 3,195,901,860" and "Magic numbers, found once".
# Run in WSL from the repo root: bash docs/results/raw/g15-perft-and-startup.sh
set -u
B=data/bin/g14_1176c5d
L=docs/results/raw/g15-perft-and-startup.log
{
  echo "# G15 2026-10-30, G14 (Ryzen 9 7940HS) under WSL2, binary $B (bench 3977846)"
  echo "# perft is single-threaded; startup = 'uci' then 'quit' through a pipe"
  for i in 1 2 3 4 5; do
    /usr/bin/time -f "startup (uci, quit): %e s" bash -c "printf 'uci\nquit\n' | $B >/dev/null"
  done
  echo "## perft 7, start position"
  /usr/bin/time -f "wall %e s" "$B" perft 7
  echo "## perft 5, Kiwipete"
  /usr/bin/time -f "wall %e s" "$B" perft 5 "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
} > "$L" 2>&1
cat "$L"
