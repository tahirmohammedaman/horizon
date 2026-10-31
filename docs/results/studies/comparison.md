# Study: HorizonClassic vs HorizonNN, three ways (G14, SPEC §10)

2026-10-30. The two engines share one search and differ only in how they
judge a position: HorizonClassic adds up handcrafted terms, HorizonNN asks
a neural net (gen2, the final net, D51). SPEC §10 says there are three
honest ways to ask which is stronger, that they measure different things,
and that the headline is **equal wall-clock** (D12), always reported beside
the **NPS ratio**. This page answers all three.

## The answer

> **HorizonNN searches about as fast as HorizonClassic (1.04× fewer nodes
> per second on the bench), needs 44% fewer nodes to reach the same depth,
> and beats it by +541 ± 48 Elo at equal time (95.8%).** On a public
> scale the two are about 3198 and 2800 CCRL Blitz, ±~100 calibration
> (rows 70–73).

| question | conditions | gen2 over Classic | games (gen2's side) | ledger |
|---|---|---|---|---|
| **equal time (headline)** | 50 ms a move, 7 workers | **+541.1 ± 47.7** (95.8%) | +940 =35 −25 | 85 |
| equal time | clock 10 s + 0.1 s, 7 workers | **+552.1 ± 46.0** (96.0%) | +934 =52 −14, 0 time forfeits | 86 |
| equal time, before the fix | 50 ms a move, 7 workers | +526.7 ± 43.8 (95.4%) | +928 =52 −20 | 74 |
| equal time, before the fix | clock 10 s + 0.1 s, 7 workers | +530.7 ± 43.4 (95.5%) | +929 =52 −19, 0 time forfeits | 75 |
| equal nodes | 5k nodes | +520.9 ± 48.2 (95.2%) | +938 =29 −33 | 76 |
| equal nodes | 20k nodes (G13) | +545.4 ± 50.2 (95.9%) | +946 =25 −29 | 58 |
| equal nodes | 100k nodes | +545.4 ± 46.5 (95.9%) | +938 =41 −21 | 77 |
| equal depth *(diagnostic)* | depth 6 | +431.5 ± 35.6 (92.3%) | +898 =50 −52 | 78 |
| equal depth *(diagnostic)* | depth 8 | +489.1 ± 40.4 (94.3%) | +919 =49 −32 | 79 |
| equal depth *(diagnostic)* | depth 10 | +453.4 ± 38.9 (93.2%) | +908 =47 −45 | 80 |

Each row is 500 colour-reversed pairs (1000 games) from `balanced8`,
played out (not adjudicated), 0 illegal moves and 0 crashes. Ratings on
the public scale: [rating-anchor.md](rating-anchor.md).

> **Added in G16b:** G16 found a search bug that only lives on a clock: gen2 reported a forced mate and then drew,
> 8 games in row 74 and 12 in row 75. It is fixed (`548f538`), and rows 85 and 86 are the same matches on the fixed
> engine: **0 and 0**. The Elo rises are inside the error bars, so the gain is not proven; the 20 draws are the
> measurement. Fixed-node and fixed-depth rows never reach the changed line, so they stand. See
> [`road-not-taken.md`](road-not-taken.md), "The bug it found", and D55.

## Speed: NPS and nodes per depth

| measure | Classic | gen2 | ratio |
|---|---|---|---|
| NPS, 16 bench positions to depth 13, median of 5 rounds, idle | 3,697 knps | 3,563 knps | **1.04×** |
| nodes to search the bench to depth 13 | 3,977,846 | 2,241,197 | **0.56×** |
| mean think time at fixed nodes, in games (100k / 20k / 5k) | 47.5 / 10.4 / 4.3 ms | 54.2 / 11.9 / 4.6 ms | 1.14× / 1.14× / 1.07× |
| total think time at fixed depth (10 / 8 / 6) | 1011 / 380 / 179 s | 756 / 319 / 166 s | 0.75× / 0.84× / 0.93× |
| median depth at equal time (50 ms / 10 s + 0.1 s) | 12 / 16 | **13 / 17** | +1 ply |

Two numbers matter. Per node, the net is barely more expensive: 1.04×
on the bench, about 1.14× in games (the harness's timing, which includes
the UCI round trip; game positions are not the bench's). Per *depth*, it
is far cheaper: the same depth-13 search takes 44% fewer nodes. Put
together, in the same time gen2 reaches one ply deeper than Classic.

SPEC §10 expected the opposite trade (written before any net existed):
NNUE "3–10× slower per node", so that equal depth would flatter it. Neither
happened. The net is incrementally updated and runs on AVX-512 (G6: 1.01×
with gen0), and the handcrafted eval it replaces is not free (king safety,
pawn structure, threats, passed pawns).

## What each question shows

**Equal time (the headline).** +541 at 50 ms and +552 on a 10 s + 0.1 s
clock agree well inside their error bars, so the result does not depend on
whether the engines manage their own clock. At 50 ms both engines stop at
40 ms (`timeman.cpp` keeps 10 ms back from a `movetime`), and both spent the
same total time (2,029 s vs 2,042 s), so the comparison is fair in the
sense D12 means.

**Equal nodes.** +521 (5k), +545 (20k), +545 (100k): within error of each
other. Over a 20× range of search effort, the gap does not grow or shrink
measurably. (The two +545.4s are a coincidence of two different
pentanomials, LW/DD 28 / WD 24 / WW 447 and LW/DD 22 / WD 39 / WW 439.)
Because NPS is nearly equal, equal nodes is nearly equal time here, and
the numbers say so: 521–545 against 541–552.

**Equal depth, the labelled diagnostic, came out lowest** (+431 to +489).
It was supposed to flatter the net, and it does the reverse: at a fixed
depth, Classic is allowed its bigger tree, 1.08× to 1.34× more time than
gen2 at depths 6 to 10. The measured fact is the tree size; *why* the
net's tree is smaller is a guess: the search's pruning (reverse futility,
null move, late-move reductions) is driven by the static eval, so a more
accurate eval lets more of it fire safely, and the move ordering follows
better scores. Depth is not a unit of work that two evals share, so
"equal depth isolates eval quality" holds only when the trees are alike.
The three depths don't form a trend (431, 489, 453, each ±36–40).

**Against the public scale.** The anchor puts the engines 398 apart
(3198 vs 2800, ±28 and ±41, rows 70–73), against 521–552 here. Engines
that share a search seem to magnify each other's differences in direct
play; this is one more data point for that, not a test of it.

## Classic's wins

Classic won 20 of 1000 games at 50 ms. Three of them started from book
lines in which gen2's own king had already walked (`balanced8` was screened
by the material-only M6 engine; G13 counted 410 of its 3000 lines walking a
king). The quickest is game 820: the book plays `1.f4 d6 2.Kf2 f6 3.g3
Kf7 4.c3 Kg6`, gen2 answers 5.e4 with 5...h6 (−1.30 at depth 10), and
Classic announces mate in 7 with 6.f5+: 6...Bxf5 7.exf5+ Kxf5 8.Qh5+ g5
9.Bh3+ Ke5 10.d4+ Kd5 11.Qf3+ Kc4 12.Na3#. The identical game happens at
100k nodes and at depth 10; on the 10 s clock gen2 searches to depth 15,
plays 5...e5 and survives the opening, but is mated on move 92; at 5k nodes and depths 6 and 8
Classic plays 5.d4 instead and gen2 wins. Tally:
[`raw/g14-classic-wins.py`](../raw/g14-classic-wins.py).

## Method

- Binary `data/bin/g14_1176c5d` (bench 3,977,846); HorizonNN =
  `EvalFile=nets/gen2/final.hnn` then `EvalMode=NNUE` (sha256
  `5491c68f…72cb`); HorizonClassic = `EvalMode=Classic`. Both confirmed
  by the new harness guard (`info string eval …`) before any game.
- `testing/run_match.py`, 500 pairs from `balanced8`, referee = the same
  binary, played out, default hash, 1 thread each. Timed rows at 7
  workers (half of WSL's 14 threads), fixed rows at 14. One Windows
  watch window was open during the timed rows (it reads the games file);
  the 50 ms row also had a cast-only recording beside it.
- NPS: `testing/nps.py` (G6's method), 5 rounds alternating the modes.
- Per-side depth and time: [`raw/g14-side-stats.py`](../raw/g14-side-stats.py)
  ([log](../raw/g14-side-stats.log)); game counts:
  [`raw/g14-recount.py`](../raw/g14-recount.py)
  ([log](../raw/g14-compare-recount.log)).
- Script [`raw/g14-compare.sh`](../raw/g14-compare.sh), stamps
  [`raw/g14-compare.log`](../raw/g14-compare.log): 89 min for all seven
  matches (50 ms 597 s, clock 4,102 s, the rest 11 min together).

## Files

Logs `raw/g14-{movetime,clock,nodes5k,nodes100k,depth6,depth8,depth10}.log`,
games `raw/g14-*-games.jsonl.gz`, NPS [`raw/g14-nps.log`](../raw/g14-nps.log),
replay page [`comparison-replays.html`](comparison-replays.html), clips
`g14-movetime-live` and `g14-game-820` (`docs/showcase/recordings.md`).
