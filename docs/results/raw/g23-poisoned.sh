#!/usr/bin/env bash
cd "$(dirname "$0")/../../.."   # the repo root (archived copy; the original ran from data/)
SF=$(find data/stockfish/stockfish -maxdepth 2 -type f -name 'stockfish*' -perm -u+x | head -1)
python3 docs/results/raw/g23-poisoned-pawns.py "$SF" 10 | tee docs/results/raw/g23-poisoned-pawns.log
