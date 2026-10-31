"""Write the show arguments for the clips: moves from the kept games."""
import gzip
import json


def row(name, ident):
    for line in open(f"data/tablebase/graded/{name}.tsv"):
        p = line.rstrip("\n").split("\t")
        if p[0] == ident:
            return p


open("data/tablebase/clip-flawless.txt", "w").write(row("gen2-100000", "hardest45")[2])
open("data/tablebase/clip-gen0.txt", "w").write(row("gen0-5000", "hardest45")[2])
open("data/tablebase/clip-classic.txt", "w").write(row("classic-5000", "hardest45")[2])
for line in gzip.open("docs/results/raw/g14-clock-games.jsonl.gz", "rt"):
    g = json.loads(line)
    if g.get("type") == "game" and g["pair"] == 56 and g["game"] == 1:
        i = next(k for k, f in enumerate(g["fens"]) if sum(c.isalpha() for c in f.split()[0]) == 3)
        open("data/tablebase/clip-claim-fen.txt", "w").write(g["fens"][i])
        open("data/tablebase/clip-claim-moves.txt", "w").write(" ".join(g["moves"][i:]))
        claims = [str(g["mates"][k]) if g["mates"][k] else "-" for k in range(i + 1, len(g["moves"]), 2)]
        open("data/tablebase/clip-claim-claims.txt", "w").write(" ".join(claims))
        print(g["fens"][i], len(g["moves"]) - i, claims)
