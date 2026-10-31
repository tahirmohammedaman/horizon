#!/usr/bin/env bash
# G16b's clip: the position of g16-mate-that-wasnt, played by the fixed engine.
cd /mnt/c/Users/tahir/projects/horizon
TB=build/showcase/horizon_tablebase
T=data/tablebase
testing/record_run.sh --note "the same position as g16-mate-that-wasnt, played by the fixed engine (gen2 vs Classic, 250 ms a move, fresh hash): 14 moves to mate, the claims counting down honestly where the buggy game shuffled to a repetition. Not the same conditions as the real game, whose hash was warm" g16b-mate-that-was 22 -- $TB show "the same position, after the fix (250 ms a move)" "$(cat $T/clip-claim-fen.txt)" "$(cat $T/clip-after-moves.txt)" --claims "$(cat $T/clip-after-claims.txt)" --ms 650
