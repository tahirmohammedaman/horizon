#!/usr/bin/env bash
# G16's clips: real tables and real games, paced for the camera.
cd /mnt/c/Users/tahir/projects/horizon
HORIZON_BUILD_DIR=showcase scripts/build.sh Release -DHORIZON_SHOWCASE=ON -DHORIZON_TESTS=OFF 2>&1 | tail -1
TB=build/showcase/horizon_tablebase
T=data/tablebase
F='K7/8/8/8/4k3/8/8/1R6 w - - 0 1'
testing/record_run.sh --note "the tablebase we didn't build in: K+R vs K then K+Q vs K solved backwards from checkmate, a frame per ply (real solver state, paced at 500 ms a ply; the real solve takes 3 s). The board shows how much of each lone-king square is solved, and the bars fill by moves to mate" g16-retrograde-solve 41 -- $TB solve --watch 500
testing/record_run.sh --note "the hardest rook ending (mate in 16, playout start hardest45): gen2 at 100k nodes on both sides, not one wasted move. The defender slips once, so it ends in 15" g16-flawless 22 -- $TB show "gen2, 100k nodes: mate in 16, no move wasted" "$F" "$(cat $T/clip-flawless.txt)" --ms 600
testing/record_run.sh --note "the same position, gen0 at 5k nodes on both sides: 115 moves wasted, and the fifty-move rule draws a game any club player wins" g16-gen0-shuffle 27 -- $TB show "gen0, 5k nodes: the same mate in 16" "$F" "$(cat $T/clip-gen0.txt)" --ms 120
testing/record_run.sh --note "the same position, HorizonClassic at 5k nodes on both sides: 72 moves wasted, then it hangs the rook" g16-classic-hangs 22 -- $TB show "HorizonClassic, 5k nodes: the same mate in 16" "$F" "$(cat $T/clip-classic.txt)" --ms 200
testing/record_run.sh --note "the bug the tablebase found: real game 56:1 of ledger row 75 (10 s + 0.1 s), gen2 is Black with rook against king. It reports forced mate at depth 1 from its hash table, the true distance never reaches zero, and the game ends drawn by repetition" g16-mate-that-wasnt 26 -- $TB show "gen2 claims a forced mate (real game, 10 s + 0.1 s)" "$(cat $T/clip-claim-fen.txt)" "$(cat $T/clip-claim-moves.txt)" --claims "$(cat $T/clip-claim-claims.txt)" --ms 650
