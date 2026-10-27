"""G10: which rows get lam 0.7 and which lam 1, through dataset.arrays's own rule."""
import sys
import numpy as np
sys.path.insert(0, "train")
import format as F  # noqa: E402
for path in sys.argv[1:]:
    r = np.array(F.read(path)[:200_000])
    _, result, known = F.targets(r)
    print(f"{path}: {len(r):,} rows, result known {int(known.sum()):,}, unknown {int((~known).sum()):,}, "
          f"labels {np.bincount(r['result'], minlength=4).tolist()} (B/D/W/unknown)")
