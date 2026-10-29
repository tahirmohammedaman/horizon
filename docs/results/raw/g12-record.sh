#!/usr/bin/env bash
# G12 footage (D47), one clip after another so they don't compete with the
# trainer or each other. Run in WSL from the repo root; log data/g12-record.log.
set -u
cd /mnt/c/Users/tahir/projects/horizon
R=testing/record_run.sh

$R --note "gen2 training, live, about 25 min in: epoch-by-epoch train/valid loss on Lichess + gen1 self-play, the RTX 4060" \
    gen2-train-live 150 -- python3 train/watch_train.py data/gen2-train.log

$R --note "the RTX 4060 during gen2 training, live (nvidia-smi every 5 s)" \
    gen2-gpu-live 90 -- python3 train/watch_gpu.py data/gen2-gpu.csv

$R --note "game 442256 (gen2 samples, gen1 vs gen1): White leaves a rook en prise on a3 for eight moves and mates on move 29" \
    g12-game-442256 75 -- python3 testing/watch_match.py --speed 2 data/g12-game-442256.jsonl
echo "== all clips done $(date -Iseconds)"
