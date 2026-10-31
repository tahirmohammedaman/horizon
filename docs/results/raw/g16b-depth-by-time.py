"""G16b: mean depth of ordinary moves over a match's wall time, in 10-minute or
100-game slices. Ordinary = first 30 plies out of book, no mate score. A slow
machine shows as a shallow slice."""
import gzip, json, statistics as st, sys, datetime
tz = datetime.timezone(datetime.timedelta(hours=3))
for path in sys.argv[1:]:
    rows = []
    for line in gzip.open(path, "rt"):
        g = json.loads(line)
        if g.get("type") != "game":
            continue
        d = [x for i, x in enumerate(g["depths"]) if i < 30 and g["mates"][i] is None and x is not None and (g["white"] if i % 2 == 0 else g["black"]) == "gen2"]
        rows.append((g["time"], d))
    rows.sort(key=lambda r: r[0])
    print(path)
    for k in range(0, len(rows), 100):
        chunk = rows[k:k + 100]
        ds = [x for _, d in chunk for x in d]
        t0 = datetime.datetime.fromtimestamp(chunk[0][0], tz).strftime("%H:%M:%S")
        t1 = datetime.datetime.fromtimestamp(chunk[-1][0], tz).strftime("%H:%M:%S")
        print(f"  {t0}-{t1} games {len(chunk)} gen2 mean depth {st.mean(ds):.2f}")
