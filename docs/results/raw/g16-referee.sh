#!/usr/bin/env bash
cd /mnt/c/Users/tahir/projects/horizon
TB=build/showcase/horizon_tablebase
SF=data/stockfish/stockfish/stockfish-linux-x86-64-universal
S=data/tablebase/g16-starts
{
echo "== start $(date -Is)"
python3 testing/tablebase/stockfish_check.py $TB $SF 5000000 $S-uniform-KQK.txt
python3 testing/tablebase/stockfish_check.py $TB $SF 50000000 $S-hardest-KQK.txt
python3 testing/tablebase/stockfish_check.py $TB $SF 5000000 $S-uniform-KRK.txt
echo "== end $(date -Is)"
} > docs/results/raw/g16-stockfish-referee.log 2>&1
