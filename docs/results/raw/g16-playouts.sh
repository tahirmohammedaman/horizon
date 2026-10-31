#!/usr/bin/env bash
# G16: every engine plays every start, both budgets, with the moves kept.
cd /mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_1176c5d
S=data/tablebase/g16-starts
ORIG=docs/results/raw/g10-datagen-shuffle-starts.txt
STARTS="$ORIG $S-uniform-KRK.txt $S-uniform-KQK.txt $S-hardest-KRK.txt $S-hardest-KQK.txt"
OUT=data/tablebase/playouts; mkdir -p $OUT
echo "== start $(date -Is)"
for nodes in 5000 100000; do
  for label in classic gen0 gen1 gen2; do
    ( s=$(date +%s)
      python3 testing/tablebase/playout.py $BIN $label $nodes $OUT/$label-$nodes.tsv $STARTS
      echo "$label $nodes done in $(( $(date +%s) - s )) s, exit $?" ) &
  done
done
wait
echo "== end $(date -Is)"
