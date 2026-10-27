"""G10: gen0's search scores on the lone-king records kept by fix_lone_king.py.

    train/.venv/Scripts/python docs/results/raw/g10-lone-king-scores.py data/gen1-fixed

Scores from the stronger side's view, and the training target they make at
--lam 0.7 now that the result says the stronger side wins.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, "train")
import format as F  # noqa: E402
from fix_lone_king import lone_king  # noqa: E402

s = []
for p in sorted(Path(sys.argv[1]).glob("*.bin")):
    r = np.array(F.read(str(p)))
    w, b = lone_king(r)
    s.append(np.concatenate([-r["score"][w].astype(np.int64), r["score"][b].astype(np.int64)]))
s = np.concatenate(s)
print(f"{len(s):,} records, score for the stronger side (cp)")
print("percentiles 1/10/25/50/75/90/99:", np.percentile(s, [1, 10, 25, 50, 75, 90, 99]).round().astype(int).tolist())
for lo, hi in ((-99999, 0), (0, 1), (1, 100), (100, 300), (300, 600), (600, 1000), (1000, 99999)):
    n = int(((s >= lo) & (s < hi)).sum())
    print(f"  [{lo}, {hi}): {n:,} ({n / len(s):.1%})")
t = 0.7 / (1 + np.exp(-s / 400)) + 0.3
print("target (1 = certain win) percentiles 10/50/90:", np.percentile(t, [10, 50, 90]).round(3).tolist())
