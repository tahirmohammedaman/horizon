"""G10: duplicate rate over datagen shards, for sets too big for g8-duplicates.py.

    train/.venv/Scripts/python docs/results/raw/g10-duplicates.py SHARD_DIR

Same two measures as g8-duplicates.py. Exact: the whole 32-byte record.
Board: occupancy + pieces + side to move (bytes 0..23 and 27), the same
position whatever its score, result or clocks. Each key is hashed to 64 bits
and counted after an in-place sort; at 2e8 keys a 64-bit collision is
expected about once in a thousand runs, so the counts are exact in practice.
Peak memory is two 8-byte keys per record (3.2 GB at 2e8); the first version
kept per-shard lists and np.unique copies, and thrashed beside training.
"""
import sys
from pathlib import Path

import numpy as np


def mix(lanes):
    h = np.zeros(len(lanes[0]), dtype=np.uint64)
    for lane in lanes:
        h ^= lane
        h *= np.uint64(0x9E3779B97F4A7C15)
        h ^= h >> np.uint64(29)
    return h


shards = sorted(Path(sys.argv[1]).glob("*.bin"))
n = sum(p.stat().st_size // 32 for p in shards)
exact = np.empty(n, dtype=np.uint64)
board = np.empty(n, dtype=np.uint64)
at = 0
for p in shards:
    r = np.fromfile(p, dtype=np.uint64).reshape(-1, 4)
    stm = (r[:, 3] >> np.uint64(24)) & np.uint64(0xFF)
    exact[at : at + len(r)] = mix([r[:, 0], r[:, 1], r[:, 2], r[:, 3]])
    board[at : at + len(r)] = mix([r[:, 0], r[:, 1], r[:, 2], stm])
    at += len(r)
for name, keys in (("exact", exact), ("board", board)):
    keys.sort()
    u = 1 + int(np.count_nonzero(keys[1:] != keys[:-1])) if n else 0
    print(f"{name}: {n:,} records, {u:,} distinct, {n - u:,} repeats ({(n - u) / n:.2%})", flush=True)
