import sys, struct
from collections import defaultdict
from pathlib import Path
where = defaultdict(list)
for p in sorted(Path(sys.argv[1]).glob("*.bin")):
    d = p.read_bytes()
    for i in range(0, len(d), 32):
        r = d[i:i+32]
        where[r[:24] + r[27:28]].append((p.name, i // 32, struct.unpack("<h", r[24:26])[0], r[26], struct.unpack("<H", r[28:30])[0], r[30]))
top = sorted(where.items(), key=lambda kv: -len(kv[1]))[:4]
for k, v in top:
    files = {f for f, *_ in v}
    plies = sorted({x[4] for x in v})
    print(len(v), "copies in", len(files), "shards; plies", plies[:6], "...", "scores", sorted({x[2] for x in v})[:6], "results", sorted({x[3] for x in v}), "rule50", sorted({x[5] for x in v})[:8])
# how many duplicate copies are within the same game-ish (same shard, index within 400)?
same = cross = 0
for k, v in where.items():
    if len(v) < 2: continue
    v = sorted(v)
    for a, b in zip(v, v[1:]):
        if a[0] == b[0] and b[1] - a[1] < 300: same += 1
        else: cross += 1
print("adjacent duplicate pairs: same shard within 300 records", same, "; otherwise", cross)
