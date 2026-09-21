#!/usr/bin/env python3
"""Write the fixture `nnue_parity_test` checks the engine against.

    train/dump_parity.py nets/gen0/last.pt data/lichess.bin data/parity

Writes two files into the output directory:

    net.hnn        the checkpoint, quantised -- exported here, from the same
                   weights, so the fixture cannot pair a net with another
                   net's evaluations
    positions.txt  <fen> ; <fp32 cp> ; <integer cp>   side to move's view

Two expectations per position, because there are two different questions:

  - the **integer** value is `export.integer_eval`, the engine's arithmetic
    redone in numpy. The engine must match it *exactly*, on every SIMD path.
    Any difference is a bug in the engine's arithmetic, however small.
  - the **fp32** value is the trained network itself. The engine must land
    within a quantisation budget of it. A feature-layout or weight-order
    mistake costs hundreds of centipawns here; quantisation costs a few
    (SPEC 8.3).

One tolerance against fp32 alone cannot tell those apart: on the first smoke
net quantisation alone cost a mean of 10 cp, which is also about what a
subtle arithmetic bug would cost. Neither kind of mistake crashes anything;
both show up as an engine that is mysteriously weaker.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parent))

import export  # noqa: E402
import format as F  # noqa: E402
from model import SCALE  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("checkpoint")
    ap.add_argument("data", help="packed records to draw positions from")
    ap.add_argument("out", help="output directory")
    ap.add_argument("--count", type=int, default=1000)
    args = ap.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    model = export.load_checkpoint(args.checkpoint).eval()
    export.write(model, out / "net.hnn", description=f"parity fixture from {args.checkpoint}")

    records = F.read(args.data)
    picks = np.linspace(0, len(records) - 1, num=min(args.count, len(records))).astype(np.int64)
    batch = np.asarray(records[picks])

    stm, nstm = F.features(batch)
    with torch.no_grad():
        cp = model(torch.from_numpy(stm), torch.from_numpy(nstm)).numpy().astype(np.float64) * SCALE
    exact = export.integer_eval(export.quantise(model), stm, nstm)

    with open(out / "positions.txt", "w") as f:
        f.write(f"# <fen> ; <fp32 cp> ; <integer cp>, by {args.checkpoint}, side to move's view\n")
        for rec, v, e in zip(batch, cp, exact):
            f.write(f"{F.fen(rec)} ; {v:.3f} ; {e}\n")

    print(f"wrote {len(batch)} positions and net.hnn to {out}")
    err = np.abs(exact - cp)
    print(f"float eval: mean |cp| {np.abs(cp).mean():.1f}, max |cp| {np.abs(cp).max():.1f}")
    print(f"quantisation: mean |int - fp32| {err.mean():.2f} cp, max {err.max():.2f} cp")
    return 0


if __name__ == "__main__":
    sys.exit(main())
