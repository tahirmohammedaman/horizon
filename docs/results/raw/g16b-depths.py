"""G16b: median depth and total think for each engine in a games file (rows 74, 81)."""
import gzip, json, statistics, sys
for path in sys.argv[1:]:
    depth = {"gen2": [], "Classic": []}
    think = {"gen2": 0, "Classic": 0}
    with gzip.open(path, "rt") as f:
        for line in f:
            g = json.loads(line)
            if g.get("type") != "game":
                continue
            for i, d in enumerate(g["depths"]):
                side = g["white"] if i % 2 == 0 else g["black"]
                if d is not None:
                    depth[side].append(d)
                think[side] += g["ms"][i] or 0
    print(path)
    for side in depth:
        print(f"  {side}: moves {len(depth[side])}, median depth {statistics.median(depth[side])}, think {think[side]/1000:.0f} s")
