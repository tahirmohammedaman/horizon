#!/bin/bash
# G7 datagen throughput probe (Classic eval; datagen cannot run NNUE yet).
set -e
cd /mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_5d599f9
LOG=docs/results/raw/g7-datagen-probe.log
: > $LOG
echo "== $(date -Is) $BIN nproc=$(nproc)" >> $LOG
for spec in "5000 1400" "20000 700" "50000 280"; do
  set -- $spec
  echo "== nodes $1 games $2 threads 14 opening-plies 8 per-game 0 (all quiet positions), default adjudication 1200cp/8 plies" >> $LOG
  /usr/bin/time -f "wall %e s, maxrss %M KB" $BIN datagen --games $2 --nodes $1 --threads 14 \
     --opening-plies 8 --per-game 0 --seed 7 --format packed --out data/scratch/g7/probe_$1.bin >> $LOG 2>&1
  ls -l data/scratch/g7/probe_$1.bin >> $LOG
done
echo "== done $(date -Is)" >> $LOG
