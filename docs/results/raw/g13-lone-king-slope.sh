# G13: the G12 probe again, with gen2 added.
# Static eval of K+R vs K and K+Q vs K with the lone king walking from the corner to the centre.
cd /mnt/c/Users/tahir/projects/horizon
fens=(
"k7/8/2K5/8/8/8/8/7R w - - 0 1"
"8/1k6/8/2K5/8/8/8/7R w - - 0 1"
"8/8/2k5/8/2K5/8/8/7R w - - 0 1"
"8/8/8/3k4/8/3K4/8/7R w - - 0 1"
"k7/8/2K5/8/8/8/7Q/8 w - - 0 1"
"8/1k6/8/2K5/8/8/7Q/8 w - - 0 1"
"8/8/2k5/8/2K5/8/7Q/8 w - - 0 1"
"8/8/8/3k4/8/3K4/7Q/8 w - - 0 1"
)
for net in nets/gen0/final.hnn nets/gen1/final.hnn nets/gen2/final.hnn classic; do
  for f in "${fens[@]}"; do
    if [ $net = classic ]; then opts=""; else opts="setoption name EvalFile value $net
setoption name EvalMode value NNUE"; fi
    printf '%s\nposition fen %s\neval\nquit\n' "$opts" "$f" | data/bin/g14_1176c5d 2>&1 | grep -iv "^info string\|^$" | tail -1 | sed "s|^|$(basename $(dirname $net))  $f  |"
  done
done
