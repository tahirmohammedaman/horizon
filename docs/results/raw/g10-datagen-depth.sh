# Depth and score at the datagen node count vs a long search, gen0 and Classic.
#   bash docs/results/raw/g10-datagen-depth.sh data/bin/g14_1176c5d
BIN=$1
for mode in NNUE Classic; do
  for g in "nodes 5000" "nodes 1000000"; do
    for p in "fen 8/5k2/8/3K4/8/8/4R3/8 w - - 0 1" "fen 8/5k2/8/3K4/8/8/4Q3/8 w - - 0 1" "startpos moves e2e4 e7e5 g1f3 b8c6 f1b5 a7a6"; do
      echo "== $mode go $g / $p"
      { printf 'uci\nsetoption name EvalFile value nets/gen0/final.hnn\nsetoption name EvalMode value %s\nisready\nposition %s\ngo %s\n' "$mode" "$p" "$g"; sleep 4; printf 'quit\n'; } \
        | "$BIN" 2>&1 | grep -E "^info depth|bestmove" | tail -2 | cut -c1-200
    done
  done
done
