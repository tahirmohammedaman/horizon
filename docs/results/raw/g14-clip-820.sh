#!/bin/bash
cd /mnt/c/Users/tahir/projects/horizon
testing/record_run.sh --note "game 820 (replay, 50 ms match): the book walks Black's king to g6; gen2 plays 5...h6 (-1.30 at depth 10), and HorizonClassic sees mate in 7 at once: 6.f5+ Bxf5 7.exf5+ Kxf5 8.Qh5+ g5 9.Bh3+ Ke5 10.d4+ Kd5 11.Qf3+ Kc4 12.Na3#. The same mate at 100k nodes and at depth 10" \
    g14-game-820 25 -- python3 testing/watch_match.py --speed 1.5 data/g14-game-820.jsonl
