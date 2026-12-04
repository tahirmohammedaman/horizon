# Study: two test suites, WAC and ERET (G23)

2026-12-04. Every engine in this project had been measured by playing games
and never by the classic test suites, because the files weren't in the repo
(M5's gate asked for > 250/300 on WAC). G23 fetched them (`tests/epd/`,
source and sha256 in its README) and added a runner, `horizon epd`. This
page gives what HorizonClassic and HorizonNN (gen2) score on them.

## The answer

> **On tactics the two engines are level, and both are near the top of the
> scale: WAC 286 and 289 of 300 at 1 s a position, 295 and 294 at 5 s.** M5's
> gate (> 250) passes with room to spare, though it was set for M5's
> material-only engine, which was not run here.

> **On ERET, the harder suite with more positional problems, the net solves
> two and a half times as many: 65 against 26 of 111 at 5 s (56 against 18
> at 1 s).** It solves 48 positions Classic misses, and Classic solves 9 it
> misses. Both of ERET's "poisoned pawn" positions show the difference.
> Classic takes the pawn at 1 s and at 5 s. The net leaves it, at both
> times. Stockfish 19 rates the grab 3.0 and 5.0 pawns worse than the
> net's move at 5 s.

| | WAC 1 s | WAC 5 s | ERET 1 s | ERET 5 s |
|---|---|---|---|---|
| HorizonClassic | 286 | **295** | 18 | 26 |
| HorizonNN (gen2) | **289** | 294 | **56** | **65** |
| both / neither | 282 / 7 | 290 / 1 | 9 / 46 | 17 / 37 |
| mean depth, Classic / NN | 19.0 / 19.1 | 21.7 / 21.9 | 19.1 / 20.3 | 23.1 / 24.4 |
| mean time to a stable solution, Classic / NN | 42 / 29 ms | 126 / 85 ms | 279 / 154 ms | 1314 / 617 ms |

## How it was run

`horizon epd FILE --movetime MS [--net nets/gen2/final.hnn]`, binary
`data/bin/g23_3869e8e` (bench 3977846, which includes the D59 clock fix),
64 MB hash, one thread. Each position gets a fresh hash table and history.

A position is solved when the move played is one of its `bm`, or none of
its `am`. "Time to a stable solution" is when the best move became a
solution and stayed one. It is averaged over the positions solved, so it
can't be compared between engines that solve different sets. SAN is parsed
by spelling every legal move (D5); none of the 411 positions was skipped.

Four runs went side by side (Classic and NN × WAC and ERET), the 1 s set
and then the 5 s set: 3 min 53 s and 18 min 38 s on the G14, on mains,
load about 2 ([log](../raw/g23-epd.log)). The search stops early on a
proven mate, so many WAC positions take less than the movetime.

## Where they differ

**WAC.** The engines differ in 9–11 positions, and neither has the edge (4
only for Classic and 7 only for NN at 1 s; 5 and 4 at 5 s). At 5 s only
WAC.145 beats both. Both play Rf3 rather than Re8, scoring +11.0 and
+15.3. Rf3 may well win too, but no referee checked it. More time only
helped: from 1 s to 5 s Classic gained 9 and the net 5, and neither lost
any.

**ERET** has a theme in every id, so the gap can be read by kind of
problem (5 s; the full table is in
[the comparison log](../raw/g23-epd-compare-eret.log)):

| theme (ERET's German) | positions | Classic | NN |
|---|---|---|---|
| Endspiel (endgame) | 26 | 7 | 10 |
| Koenigsangriff (king attack) | 8 | 1 | 5 |
| Entwicklung (development) | 7 | 1 | 7 |
| Rochadeangriff (attack on the castled king) | 3 | 0 | 3 |
| Vergifteter Bauer (poisoned pawn) | 2 | 0 | 2 |
| Laeuferpaar (bishop pair) | 2 | 2 | 0 |

The net's lead is widest where the answer is a judgement rather than a
calculation: development (7 of 7 against 1), king attacks, sacrifices whose
payoff lies beyond the horizon. Classic's 9 own solutions include both
bishop-pair positions, which its handcrafted bishop-pair term may explain.
That is a guess, not tested. The net searches about one ply deeper in the
same time (24.4 against 23.1 at 5 s), as it did in games (G14). Depth
alone can't explain a 2.5× gap, though: Classic at 5 s (depth 23.1)
solves fewer than the net at 1 s (depth 20.3), 26 against 56.

### The poisoned pawns

[`raw/g23-poisoned-pawns.log`](../raw/g23-poisoned-pawns.log): Stockfish 19,
10 s a move, one thread, each candidate move searched on its own
(`searchmoves`). Scores are from the side to move.

| position | Classic plays | its score | NN plays | Stockfish: the grab | Stockfish: NN's move | Stockfish's own |
|---|---|---|---|---|---|---|
| ERET 028, `am Rxb7` | Rxb7 (1 s and 5 s) | +2.10, +1.66 | Ra4 (both) | **−2.42** (Rxb7 Nf3+) | +0.56 (Ra4 Nd3) | Ra4, +0.49 |
| ERET 092, `am Qxg2` | Qxg2 (1 s and 5 s) | −0.30, −0.28 | Bd7 (1 s), Rf7 (5 s) | **−6.37** (Qxg2 Rag1 Qxf2+ Kc1 Rf7 Rg6) | −1.94 (Bd7), −1.42 (Rf7) | Rf7, −1.30 |

In both, Classic counts a pawn up and doesn't see the price. In 028 the
knight comes to f3 with check. In 092 the queen leaves its king, and
White's rooks take the g-file it opened. At 5 s the net plays Stockfish's
own move in both positions.

### The knight promotion (ERET 089, `bm e8N`)

The net promotes to a knight at both times. Classic plays Rd1 and scores it
+22.9 at 5 s, so it thinks it is winning anyway. Whether Rd1 also wins
was not checked.

## Caveats

- One run each, at one movetime per column. A position near the edge can
  flip between runs (the clock decides when the search stops). The
  differences of 4 or 5 on WAC are inside that noise. The 39 on ERET are
  not.
- The suites' own answers are taken as given, apart from the two poisoned
  pawns, which Stockfish confirmed. WAC is the revised edition, which
  accepts extra solutions in 22 positions found by later analysis (see
  `tests/epd/README.md`).
- Single thread, on a laptop. Published suite scores for other engines
  use other hardware and times, so they don't compare directly.

## Files

- [`tests/epd/`](../../../tests/epd/): the suites, their provenance and checksums
- `engine/src/tools/epd.cpp`: the runner
- `raw/g23-epd-{classic,nn}-{wac,eret}-{1000,5000}.log`: every position, the
  move played, depth, score and time found, e.g.
  [`raw/g23-epd-nn-eret-5000.log`](../raw/g23-epd-nn-eret-5000.log)
- [`raw/g23-epd-compare.py`](../raw/g23-epd-compare.py),
  [`raw/g23-epd-compare-wac.log`](../raw/g23-epd-compare-wac.log),
  [`raw/g23-epd-compare-eret.log`](../raw/g23-epd-compare-eret.log): who
  solved what, by theme, and 1 s against 5 s
- [`raw/g23-poisoned-pawns.py`](../raw/g23-poisoned-pawns.py),
  [`raw/g23-poisoned-pawns.log`](../raw/g23-poisoned-pawns.log): the referee
