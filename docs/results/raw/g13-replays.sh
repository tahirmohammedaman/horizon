#!/bin/bash
# G13: replay page for gen2's gate matches (as G11's gen1-replays.html).
cd /mnt/c/Users/tahir/projects/horizon
.venv/bin/python testing/export_games.py data/bin/g14_1176c5d docs/results/studies/gen2-replays.html \
    --match "gen2 vs gen1, SPRT, 20k nodes=data/g13-sprt.jsonl" \
    --match "gen2 vs gen1, 50 ms=data/g13-movetime-games.jsonl" \
    --match "gen2 vs Classic, 20k nodes=data/g13-classic-games.jsonl"
