#!/usr/bin/env bash
cd /mnt/c/Users/tahir/projects/horizon
TB=build/showcase2/horizon_tablebase
G=data/tablebase/graded
for f in data/tablebase/playouts/*.tsv; do
  b=$(basename $f .tsv); cp $f $G/$b.tsv; $TB grade $f > $G/$b.grade.tsv || echo "FAILED $b"
done
$TB grade $G/real.tsv > $G/real.grade.tsv || echo FAILED real
