#!/bin/bash
# G13: replay page for the rating anchor's four matches.
cd /mnt/c/Users/tahir/projects/horizon
.venv/bin/python testing/export_games.py data/bin/g14_1176c5d docs/results/studies/rating-anchor-replays.html \
    --match "gen2 vs Stockfish 3006, 60+0.6=data/g13-anchor/nn-sf3006-60_0.6.jsonl" \
    --match "gen2 vs Stockfish 3190, 60+0.6=data/g13-anchor/nn-sf3190-60_0.6.jsonl" \
    --match "Classic vs Stockfish 2625, 60+0.6=data/g13-anchor/classic-sf2625-60_0.6.jsonl" \
    --match "Classic vs Stockfish 2925, 60+0.6=data/g13-anchor/classic-sf2925-60_0.6.jsonl"
