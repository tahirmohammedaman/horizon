"""How often a training set has a lone king against material, and its labels.

    train/.venv/Scripts/python docs/results/raw/g10-bare-king-count.py data/lichess.bin "data/gen1/*.bin"

Each argument is a file or a glob, totalled together. Counts records whose
one side is a bare king while the other has at least a rook's worth (R, Q,
or two minors): the endings that g10-datagen-strength.py found gen0 failing
to convert. Prints the game-result labels those records carry.
"""

import glob
import sys

import numpy as np

sys.path.insert(0, "train")
import format as fmt  # noqa: E402

VAL = np.zeros(16, dtype=np.int64)
for code, v in zip(range(1, 7), (1, 3, 3, 5, 9, 0)):
    VAL[code] = VAL[code + 8] = v

for pattern in sys.argv[1:]:
    total = small = bare = 0
    labels = np.zeros(4, dtype=np.int64)
    for path in sorted(glob.glob(pattern)):
        recs = fmt.read(path)
        total += len(recs)
        for i in range(0, len(recs), 8_000_000):
            r = recs[i : i + 8_000_000]
            few = r[np.bitwise_count(r["occupancy"]) <= 6]
            small += len(few)
            if not len(few):
                continue
            b = fmt.board(few)
            mat = VAL[b]
            white = ((b >= 1) & (b <= 5)).sum(1)
            black = ((b >= 9) & (b <= 13)).sum(1)
            wmat = np.where(b <= 6, mat, 0).sum(1)
            bmat = np.where(b >= 9, mat, 0).sum(1)
            sel = ((white == 0) & (bmat >= 5)) | ((black == 0) & (wmat >= 5))
            bare += int(sel.sum())
            labels += np.bincount(few["result"][sel], minlength=4)
    print(
        f"{pattern}: {total:,} records; <= 6 pieces {small:,} ({small / total:.3%}); "
        f"bare king vs >= a rook {bare:,} ({bare / total:.4%}); labels: black win {labels[0]:,}, "
        f"draw {labels[1]:,}, white win {labels[2]:,}, unknown {labels[3]:,}",
        flush=True,
    )
