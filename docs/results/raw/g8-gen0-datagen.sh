#!/bin/bash
# G8 measurement: gen0 NNUE self-play datagen, the D44 settings, ~2 min.
set -e
cd /mnt/c/Users/tahir/projects/horizon
scripts/build.sh Release > /dev/null
BIN=build/Release/horizon
OUT=data/scratch/g8/measure
LOG=docs/results/raw/g8-gen0-datagen.log
rm -rf $OUT data/scratch/g8/measure.jsonl
: > $LOG
echo "== $(date -Is) $(git rev-parse --short HEAD)+wip nproc=$(nproc)" >> $LOG
$BIN bench 13 2>&1 | grep "Nodes searched" >> $LOG
echo "== datagen gen0, D44 settings, stop at 400k positions" >> $LOG
/usr/bin/time -f "wall %e s, maxrss %M KB" $BIN datagen --net nets/gen0/final.hnn --nodes 5000 \
  --threads 14 --positions 400000 --per-game 0 --format packed \
  --opening-plies 8 --opening-plies-max 10 --opening-max-score 150 \
  --sample-games data/scratch/g8/measure.jsonl --sample-every 500 \
  --seed 1 --out $OUT >> $LOG 2>&1
ls -l $OUT >> $LOG
echo "== done $(date -Is)" >> $LOG
