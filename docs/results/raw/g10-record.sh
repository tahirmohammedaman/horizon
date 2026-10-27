#!/usr/bin/env bash
# G10 footage (D47), one clip after another so they don't compete with the
# trainer or each other. Run in WSL from the repo root; log data/g10-record.log.
set -u
cd /mnt/c/Users/tahir/projects/horizon
R=testing/record_run.sh

$R --note "gen1 training, live, about 25 min in: epoch-by-epoch train/valid loss on Lichess + gen0 self-play, ~680k pos/s on the RTX 4060" \
    gen1-train-live 150 -- python3 train/watch_train.py data/gen1-train.log

$R --note "the RTX 4060 during gen1 training, live (nvidia-smi every 5 s)" \
    gen1-gpu-live 90 -- python3 train/watch_gpu.py data/gen1-gpu.csv

$R --note "the lone-king fix (D48), re-run for the camera into a throwaway directory: 56 shards relabelled and thinned, 29.65M lone-king records found, 2.96M kept" \
    g10-fix-lone-king 150 -- train/.venv/Scripts/python.exe -u train/fix_lone_king.py data/gen1 data/scratch/gen1-fixed-rerun --keep 0.1 --seed 0

$R --below "MODE=Classic python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl" --below-rows 10 \
    --note "gen0 thinks a new rook beats a new queen: every underpromotion in the samples, promoted both ways and evaluated (top: gen0; below: Classic, the control)" \
    g10-promotion-probe 120 -- python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl

$R --note "game 83843 (gen1 samples, first start): 108.g8=N, fifty moves of R+B+N vs a lone king, 157.Rb2?? Kxb2, drawn at the ply cap" \
    g10-game-83843 95 -- python3 testing/watch_match.py --speed 5 data/g10-game-83843.jsonl
echo "== all clips done $(date -Iseconds)"
