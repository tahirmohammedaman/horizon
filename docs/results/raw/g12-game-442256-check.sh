# G12: deeper searches at the two decision points of gen2-samples game 442256
# (gen1 vs gen1): 14.f5 (leaving Ra3 to Bf8xa3) and 15.Bh5 (not recapturing).
cd /mnt/c/Users/tahir/projects/horizon
B=data/bin/g14_1176c5d
for fen in "r1bqkb1r/1np2pp1/1n2p2p/p2pP3/3N1P2/R2PN3/1PP1B1PP/2BQ1RK1 w kq - 2 14" \
           "r1bqk2r/1np2pp1/1n2p2p/p2pPP2/3N4/b2PN3/1PP1B1PP/2BQ1RK1 w kq - 0 15"; do
  for mode in NNUE Classic; do
    if [ $mode = NNUE ]; then o="setoption name EvalFile value nets/gen1/final.hnn
setoption name EvalMode value NNUE"; else o=""; fi
    echo "== $mode, $fen"
    printf '%s\nsetoption name Hash value 256\nposition fen %s\ngo nodes 5000000\n' "$o" "$fen" | \
      (cat; sleep 60) | timeout 60 $B | grep -E "^info depth (1[0-9]|2[0-9]) .*score|^bestmove" | tail -2 | cut -c1-200
  done
done
