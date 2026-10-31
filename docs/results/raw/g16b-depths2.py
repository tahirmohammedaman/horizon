"""G16b: depth and ms distributions for rows 74 and 81, on moves that are not mate claims."""
import gzip, json, statistics as st, sys
for path in sys.argv[1:]:
    d = {"gen2": [], "Classic": []}; ms = {"gen2": [], "Classic": []}
    with gzip.open(path, "rt") as f:
        for line in f:
            g = json.loads(line)
            if g.get("type") != "game": continue
            for i, x in enumerate(g["depths"]):
                if i >= 30 or g["mates"][i] is not None or x is None: continue
                side = g["white"] if i % 2 == 0 else g["black"]
                d[side].append(x); ms[side].append(g["ms"][i] or 0)
    print(path)
    for s in d:
        c = {k: sum(1 for x in d[s] if x == k) for k in range(9, 16)}
        tot = len(d[s])
        print(f"  {s}: n {tot} mean depth {st.mean(d[s]):.3f} median {st.median(d[s])} mean ms {st.mean(ms[s]):.2f}  dist " + " ".join(f"{k}:{100*v/tot:.0f}%" for k, v in c.items()))
