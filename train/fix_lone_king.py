#!/usr/bin/env python3
"""Relabel and thin the lone-king endings in self-play records.

    train/.venv/Scripts/python train/fix_lone_king.py data/gen1 data/gen1-fixed --keep 0.1

gen0 cannot convert a bare king against a rook or a queen: its scores there
are a few hundred centipawns and flat, so a shallow search wanders until the
fifty-move rule (studies/gen1-datagen-games.md). Its self-play therefore
labels a forced win a draw, and one gen1 record in six is such an ending.
This pass, per shard:

  - finds the records where one side has only its king and the other has at
    least one rook or queen (so K+N+N, a real draw, is left alone);
  - sets their result to a win for the stronger side;
  - keeps a random `--keep` fraction of them, and every other record as is.

The score is left as gen0 searched it. The relabel is safe because datagen
only writes positions whose best move is not a capture, so a bare king that
could take a hanging rook has already been dropped. Stalemate traps are the
one case this cannot see.

Output shards keep their names, so the trainer's per-file holdout still
holds out the tail of each one. The input is not changed.
"""

from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

import numpy as np

import format as F

ROOK, QUEEN, BLACK = 4, 5, 8
CHUNK = 4_000_000


def lone_king(records: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Masks of records where White, or Black, has only its king against at
    least a rook or a queen. Read from the nibbles, without building a board."""
    raw = records["pieces"]
    nib = np.empty((len(records), 32), dtype=np.uint8)
    nib[:, 0::2] = raw & 0xF
    nib[:, 1::2] = raw >> 4
    count = np.bitwise_count(records["occupancy"]).astype(np.int64)
    valid = np.arange(32) < count[:, None]

    white = valid & (nib >= 1) & (nib <= 6)
    black = valid & (nib >= 9) & (nib <= 14)
    ptype = nib & 7
    major = (ptype == ROOK) | (ptype == QUEEN)
    white_major = (white & major).any(axis=1)
    black_major = (black & major).any(axis=1)

    white_bare = (white.sum(axis=1) == 1) & black_major
    black_bare = (black.sum(axis=1) == 1) & white_major
    return white_bare, black_bare


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src", type=Path)
    ap.add_argument("dst", type=Path)
    ap.add_argument("--keep", type=float, default=0.1, help="fraction of lone-king records kept")
    ap.add_argument("--seed", type=int, default=0)
    args = ap.parse_args()

    shards = sorted(args.src.glob("*.bin"))
    if not shards:
        print(f"no shards in {args.src}", file=sys.stderr)
        return 2
    args.dst.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(args.seed)

    total = found = kept = written = 0
    before = np.zeros(4, dtype=np.int64)
    t0 = time.time()
    for path in shards:
        recs = F.read(str(path))
        tmp = args.dst / (path.name + ".tmp")
        with open(tmp, "wb") as out:
            for i in range(0, len(recs), CHUNK):
                r = np.array(recs[i : i + CHUNK])
                white_bare, black_bare = lone_king(r)
                hit = white_bare | black_bare
                before += np.bincount(r["result"][hit], minlength=4)
                r["result"][white_bare] = F.BLACK_WIN
                r["result"][black_bare] = F.WHITE_WIN
                keep = ~hit | (rng.random(len(r)) < args.keep)
                out.write(r[keep].tobytes())
                total += len(r)
                found += int(hit.sum())
                kept += int((hit & keep).sum())
                written += int(keep.sum())
        tmp.replace(args.dst / path.name)
        print(f"{path.name}: {len(recs):,} records, {time.time() - t0:.0f} s", flush=True)

    print(
        f"{len(shards)} shards, {total:,} records; lone king vs a rook or queen {found:,} "
        f"({found / total:.3%}), their old labels: black win {before[0]:,}, draw {before[1]:,}, "
        f"white win {before[2]:,}, unknown {before[3]:,}; kept {kept:,} of them (--keep {args.keep}, "
        f"--seed {args.seed}); wrote {written:,} records to {args.dst} in {time.time() - t0:.0f} s",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
