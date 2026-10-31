#!/usr/bin/env bash
cd /mnt/c/Users/tahir/projects/horizon
L=docs/results/raw/g16-solve.log
TB=build/showcase/horizon_tablebase
{
echo "== solve ($(date -Is))"; time $TB solve
echo "== verify"; time $TB verify
echo "== krkopt (UCI KRK, Bain & van Hoff 1994)"; sha256sum data/tablebase/krkopt/krkopt.data; time $TB krkopt data/tablebase/krkopt/krkopt.data
echo "== tables"; sha256sum data/tablebase/KRK.bin data/tablebase/KQK.bin
} > $L 2>&1
cat $L
