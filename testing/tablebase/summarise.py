#!/usr/bin/env python3
"""Tables from the graded playouts and real games (G16).

    py -3.12 testing/tablebase/summarise.py DIR

DIR holds LABEL-NODES.tsv (playout.py) with LABEL-NODES.grade.tsv (`grade`
output, same order), and real.tsv with real.grade.tsv.

Terms:
  perfect   a strong-side move that keeps the fastest mate
  wasted    moves added to the mate by the strong side's slower moves
  gifted    moves taken off it by the defender's slower replies
  chance    what a random legal move would have scored as perfect
  thrown    a strong-side move from a won position to a drawn one
  flawless  a mate with no wasted strong-side move

best moves and moves taken are over the mated games only, and the defender is
the same engine, so moves taken can beat the best when it defends badly. The
strong-side measures are perfect moves and wasted/game.
"""

import collections
import csv
import os
import sys

directory = sys.argv[1]
ENGINES = ["gen0", "gen1", "gen2", "classic"]
BUDGETS = [5000, 100000]
SETS = {"draw-fifty": "the 223", "uniform": "uniform", "hardest": "hardest"}


def grades(path: str) -> list[dict]:
    with open(path, encoding="ascii", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def load(label: str, nodes: int) -> list[dict]:
    base = f"{directory}/{label}-{nodes}"
    rows = grades(base + ".grade.tsv")
    games = open(base + ".tsv", encoding="ascii").read().splitlines()
    assert len(rows) == len(games), base
    for row, game in zip(rows, games):
        _, _, moves, result, reason, sig = game.split("\t")
        row.update(result=result, set=SETS.get(reason, reason), sig=sig, plies=len(moves.split()))
    return rows


def number(rows, key):
    return sum(int(r[key]) for r in rows)


def line(title, rows, sink):
    """One row of the table: only games graded from a won entry."""
    won = [r for r in rows if r["status"] in ("mate", "open", "thrown")]
    if not won:
        return
    mates = [r for r in won if r["status"] == "mate"]
    moves = number(won, "perfect") + number(won, "slower")
    best = number(mates, "start_moves")
    taken = number(mates, "attacker_moves")
    chance = sum(float(r["chance"]) for r in won) / max(1, number(won, "attacker_moves"))
    results = collections.Counter(r["result"] for r in won if r["status"] != "mate")
    sink(f"| {title} | {len(won)} | {len(mates)} | {sum(r['status'] == 'thrown' for r in won)} | "
         f"{sum(r['status'] == 'open' for r in won)} | "
         f"{sum(int(r['wasted']) == 0 for r in mates)} | "
         f"{best / max(1, len(mates)):.1f} | {taken / max(1, len(mates)):.1f} | "
         f"{100 * number(won, 'perfect') / max(1, moves):.1f}% | {100 * chance:.1f}% | "
         f"{number(won, 'wasted') / len(won):.1f} | {number(won, 'gifted') / len(won):.1f} | "
         f"{max(int(r['worst']) for r in won)} | {dict(results) or ''} |")


HEADER = ("| | games won on entry | mated | win thrown | still won at the end | best moves | moves taken | "
          "perfect moves | a random move | wasted/game | gifted/game | worst single move | "
          "other endings |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|")

print("# Playouts: one engine on both sides\n")
everything = {(e, n): load(e, n) for e in ENGINES for n in BUDGETS}
for table in ("KRK", "KQK"):
    for group in ("the 223", "uniform", "hardest"):
        print(f"\n## {table}, {group}\n\n{HEADER}")
        for nodes in BUDGETS:
            for engine in ENGINES:
                rows = [r for r in everything[engine, nodes] if r["table"] == table and r["set"] == group]
                # In the 223 only the pure three-piece starts: the others enter later,
                # from a position the engine chose.
                if group == "the 223":
                    rows = [r for r in rows if r["entry_ply"] == "0"]
                line(f"{engine} {nodes // 1000}k", rows, print)

print("\n## The 223, every start that ever reached a table (entered at any ply)\n\n" + HEADER)
for nodes in BUDGETS:
    for engine in ENGINES:
        rows = [r for r in everything[engine, nodes] if r["set"] == "the 223" and r["entry_ply"] != "0" and r["table"] != "-"]
        line(f"{engine} {nodes // 1000}k", rows, print)

print("\n# Real games\n")
path = f"{directory}/real.grade.tsv"
if os.path.exists(path):
    rows = grades(path)
    games = open(f"{directory}/real.tsv", encoding="ascii").read().splitlines()
    assert len(rows) == len(games)
    for row, game in zip(rows, games):
        _, _, _, reason, white, black = game.split("\t")
        row.update(result=reason, source=row["id"].split(":")[0], engine=white if row["strong"] == "w" else black)
    tally = collections.Counter(r["status"] for r in rows)
    print(f"{len(rows)} games reached the tables; status {dict(tally)}\n")
    print(HEADER)
    for engine in sorted({r["engine"] for r in rows}):
        line(engine, [r for r in rows if r["engine"] == engine], print)
    print("\n## By source\n\n" + HEADER)
    for source in sorted({r["source"] for r in rows}):
        line(source, [r for r in rows if r["source"] == source], print)
    print("\n## Won on entry, not mated, and not cut short by adjudication\n")
    for r in rows:
        if r["status"] in ("open", "thrown") and not r["result"].startswith("adjudicated"):
            print(f"{r['id']} {r['table']} strong={r['engine']} {r['status']} entry mate in {r['start_moves']}, "
                  f"attacker played {r['attacker_moves']}, wasted {r['wasted']}, left {r['left_moves']}, ended {r['result']}")
