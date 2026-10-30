#!/bin/bash
# G14: replay page for the Classic vs NN comparison (SPEC §10).
cd /mnt/c/Users/tahir/projects/horizon
.venv/bin/python testing/export_games.py data/bin/g14_1176c5d docs/results/studies/comparison-replays.html \
    --match "equal time, 50 ms a move=data/g14-movetime-games.jsonl" \
    --match "equal time, 10 s + 0.1 s=data/g14-clock-games.jsonl" \
    --match "equal nodes, 5k=data/g14-nodes5k-games.jsonl" \
    --match "equal nodes, 100k=data/g14-nodes100k-games.jsonl" \
    --match "equal depth, 6=data/g14-depth6-games.jsonl" \
    --match "equal depth, 8=data/g14-depth8-games.jsonl" \
    --match "equal depth, 10=data/g14-depth10-games.jsonl"
