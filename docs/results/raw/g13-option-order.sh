#!/bin/bash
# G13: does the order of EvalMode / EvalFile matter? (The anchor script sent
# EvalMode=NNUE before EvalFile.) Static eval of one position each way.
cd /mnt/c/Users/tahir/projects/horizon
BIN=data/bin/g14_1176c5d
FEN="r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4"
echo "# $(date -Is) $BIN, position $FEN"
echo "## mode first (as data/g13-anchor.sh scout sent it)"
printf 'uci\nsetoption name EvalMode value NNUE\nsetoption name EvalFile value nets/gen2/final.hnn\nisready\nposition fen %s\neval\nquit\n' "$FEN" | $BIN 2>&1 | grep -v -E '^(id|option|uciok)'
echo "## file first (as data/g13-gate.sh sent it)"
printf 'uci\nsetoption name EvalFile value nets/gen2/final.hnn\nsetoption name EvalMode value NNUE\nisready\nposition fen %s\neval\nquit\n' "$FEN" | $BIN 2>&1 | grep -v -E '^(id|option|uciok)'
echo "## Classic"
printf 'uci\nisready\nposition fen %s\neval\nquit\n' "$FEN" | $BIN 2>&1 | grep -v -E '^(id|option|uciok)'
