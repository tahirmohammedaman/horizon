"""G8: duplicate rate over datagen shards (32-byte packed records).

    python g8-duplicates.py SHARD_DIR

Exact: the whole record. Board: occupancy + pieces + side to move (bytes
0..23 and 27), i.e. the same position whatever its score, result or clocks.
"""
import sys
from collections import Counter
from pathlib import Path

records = []
for p in sorted(Path(sys.argv[1]).glob("*.bin")):
    data = p.read_bytes()
    assert len(data) % 32 == 0, p
    records += [data[i:i + 32] for i in range(0, len(data), 32)]

n = len(records)
exact = Counter(records)
board = Counter(r[:24] + r[27:28] for r in records)
results = Counter(r[26] for r in records)
print(f"records {n}")
print(f"exact duplicates {n - len(exact)} ({100 * (n - len(exact)) / n:.2f}%)")
print(f"board duplicates {n - len(board)} ({100 * (n - len(board)) / n:.2f}%)")
top = board.most_common(3)
print("most repeated boards:", [c for _, c in top])
print("results (0 B, 1 D, 2 W):", dict(sorted(results.items())))
