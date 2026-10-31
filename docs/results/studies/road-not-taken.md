# Study: the road not taken, a perfect referee for the lone-king endings (G16)

2026-10-31. D52 kept any endgame solver out of the engines, so what they
play stays their own. This study builds one anyway, outside them, for a
single job: to mark their homework. It solves K+R vs K and K+Q vs K
perfectly and grades every move gen0, gen1, gen2 and HorizonClassic play
there. Nothing here touches the engines, the datagen or the training.

## The answer

> **gen2 mates every rook and queen ending we gave it at 100k nodes, and
> 81–89% of its moves there are perfect, level with handcrafted Classic. A
> random legal move is perfect 10.8% of the time.** From the hardest rook
> positions at 5k nodes, gen0 mates 17 of 50, gen1 30, Classic 35, and
> gen2 all 50.

> **The referee also found a bug the node-limited tests could not see.**
> On a clock, a mate score ends the search at once, even at depth 1 from a
> hash-table hit. gen2 claimed forced mate and then drew by repetition in
> **12 of 1000** games on the 10 s + 0.1 s clock and **8 of 1000** at
> 50 ms. A one-line patch took the 50 ms count to **0**. Nothing changed in
> the engine: the decision is D55's, and the user's.

## The tables

`testing/tablebase/horizon_tablebase.cpp`, built only with
`-DHORIZON_SHOWCASE=ON`. It has no rules of its own. Each node is a FEN
given to `Position`, which refuses illegal ones. Each edge comes from
`generate<LEGAL>` and `do_move`. Retrograde analysis then walks that graph
backwards from the checkmates: a strong-side node is won when one child is,
a weak-side node is lost when all its children are, and whatever is left is
a draw. No board symmetry is used: 524,288 nodes per table.

| | K+R vs K | K+Q vs K |
|---|---|---|
| legal, strong side to move | 175,168 | 144,508 |
| legal, lone king to move | 223,944 | 223,944 |
| drawn, strong side to move | **0** | **0** |
| drawn, lone king to move | 22,244 | 23,048 |
| checkmates (distance 0) | 216 | 364 |
| longest mate | **16 moves** | **10 moves** |
| positions at the longest mate, strong side to move | 916 | 8 |

Both tables solve in 3.1 s on one core. D52 guessed "a few % of datagen
compute" for a solver. It is about three seconds. The fifty-move rule never
matters here, since the longest mate is 16.

## Why the tables can be trusted

| check | result |
|---|---|
| the known longest mates | 16 and 10 ✓ |
| forward proof: every value re-derived from its children through the engine, independent of the solve | 0 wrong of 767,564 |
| **the 1994 UCI KRK database** (Bain & van Hoff, 28,056 positions, depth of win for each) | **28,056 of 28,056 agree** |
| Stockfish 19 as referee, queen: 200 random won positions at 5M nodes, the 8 hardest at 50M | **208 of 208 the same mate length** |
| Stockfish 19 as referee, rook: 200 random won positions at 5M nodes | 181 the same, 19 longer (it stopped early), **0 shorter** |
| grading identity: start distance + wasted − gifted = moves played, every mated game | held on all of them (the tool aborts if not) |

A shorter mate from Stockfish would prove a table wrong; there were none.
The database's own notes say it is "not guaranteed correct", which makes
the exact match a check on both. It isn't redistributed here: the file came
from the UCI repository, sha256 `497b61d2…c7a9` in `raw/g16-solve.log`.

## Grading the engines

Each engine plays both sides at fixed nodes, as the G10–G13 playouts did.
The first 223 games reproduce those logs game for game
(`raw/g16-reproduce-playouts.log`, all six setups, 223 of 223). Beyond them,
because those 223 came from gen0's failures and are not a fair sample: 200
uniformly random won positions per table, the strong side to move, and the
hardest (50 rook at mate in 16, all 8 queen at mate in 10).

**Perfect** means the move keeps the fastest mate. **Mated** counts wins.
Both sides are the same engine, so a slow win can be helped by a bad defence;
the strong-side measure is the perfect-move share.

| random won starts | K+R mated /200 | K+R perfect | K+Q mated /200 | K+Q perfect |
|---|---|---|---|---|
| gen0 5k | 67 | 24.6% | 59 | 23.0% |
| gen1 5k | 142 | 37.9% | 194 | 57.9% |
| **gen2 5k** | **200** | **72.1%** | 194 | 54.3% |
| Classic 5k | 170 | 50.3% | 198 | 66.0% |
| gen0 100k | 141 | 38.3% | 169 | 42.9% |
| gen1 100k | 191 | 66.3% | 200 | 89.5% |
| **gen2 100k** | **200** | **89.0%** | **200** | 88.0% |
| Classic 100k | 200 | 88.3% | 200 | 90.1% |

| hardest starts | K+R (mate in 16) mated /50 | K+R perfect | K+Q (mate in 10) mated /8 | K+Q perfect |
|---|---|---|---|---|
| gen0 5k | 17 | 24.5% | 2 | 27.9% |
| gen1 5k | 30 | 33.3% | 7 | 45.4% |
| **gen2 5k** | **50** | **67.1%** | 8 | 66.3% |
| Classic 5k | 35 | 42.2% | 8 | 65.8% |
| gen0 100k | 37 | 44.9% | 4 | 32.5% |
| gen1 100k | 47 | 68.3% | 8 | 77.9% |
| **gen2 100k** | **50** | **84.2%** | 8 | 81.1% |
| Classic 100k | 50 | 80.3% | 8 | 82.4% |

A random legal move along these games would have been perfect 12–16% of the
time on the rook, 8–18% on the queen. The full tables, with thrown wins,
stalemates, flawless mates and worst single moves, are in
[`raw/g16-grades.md`](../raw/g16-grades.md).

- **Where gen2 still loses points:** the queen at 5k, where it is behind
  Classic (54.3% vs 66.0% perfect; 194 vs 198 mated) and level with gen1.
  The rook is the ending self-play taught it; a guess at why is that the
  queen's mates are short enough that gen0 already reached some of them.
- **The defence shares the credit.** gen2 at 100k from a mate in 16 takes
  16.1 moves on average, but it wastes 3.4 moves a game and its defence
  gives 3.3 back. The honest number is 84.2%, not "16.1 of 16".
- **gen0 finds the wrong way to fail on the queen:** 13 stalemates in 200
  at 5k. At the same budget Classic has none on those 200, and gen2 and gen1
  one each.

## What the evaluation alone knows

`evalmap` takes every won position with the strong side to move and asks
the static evaluation, with no search at all. **Rank correlation** is
Spearman between eval and the true distance: negative is right, closer
mates scoring higher. **One-ply perfect** is how often the move with the
best static score is a perfect move.

| | K+R correlation | K+R one-ply perfect | K+R throws the win | K+Q correlation | K+Q one-ply perfect | K+Q throws the win |
|---|---|---|---|---|---|---|
| random move | – | 10.8% | 7.7% | – | 10.6% | 7.2% |
| gen0 | **−0.012** | **7.5%** | 1.9% | **+0.200** | **8.1%** | 2.9% |
| gen1 | −0.390 | 17.4% | 2.6% | −0.209 | 16.5% | 6.5% |
| gen2 | −0.457 | **23.4%** | 2.7% | −0.288 | **18.6%** | 3.9% |
| Classic | −0.551 | 21.3% | 1.3% | −0.364 | 15.2% | 2.7% |

- gen0's instinct knows nothing about distance on the rook, is **backwards**
  on the queen, and picks perfect moves **less often than chance**. It does
  hang the piece less often than chance, so it knows the piece matters.
- gen2's mean eval by true distance on the rook falls almost in a straight
  line: about 720 cp at mate in 3, 510 cp at mate in 16
  ([`raw/g16-evalmap.log`](../raw/g16-evalmap.log)). No distance was ever in
  its labels (D48 gave results, and its parent's scores).
- Classic keeps the better correlation: its hand-written endgame king table
  says outright that the corner is where a king is lost (`psqt.h`). gen2's
  single move is nonetheless perfect more often.

## Real games

All 14 archived files from G13 and G14: 420 games reached a table, 68 of
them drawn on arrival (the piece was hanging, the end of an exchange). Of
the 352 won on arrival, 257 were mated, 84 adjudicated, and **11 were
drawn**, with no piece ever thrown away. D52 read its 13 anchor games as "none
failed to convert"; that was true of those 13, and is not true of these.

| drawn from a won table position | games | what happened |
|---|---|---|
| gen1, fifty-move rule, 20k nodes (row 56) | 5 | the old flat evaluation, no mate score |
| Classic, fifty-move rule, depth 8 (row 79) | 1 | a low fixed depth |
| gen1, repetition, 50 ms (row 57) | 3 | the mate-stop bug, below |
| gen2, repetition, 50 ms (row 57) and 10 s + 0.1 s (row 75) | 2 | the mate-stop bug, below |

## The bug it found

In gen2's two drawn games the logs show a mate score at **depth 1**, move
after move, with distances the table says are wrong (mate in 29 claimed,
true distance 14). Then `Re5, Re4, Re5, Re4` until the threefold.

The line is `search.cpp:761`:

```cpp
if (std::abs(score) >= VALUE_MATE_IN_MAX_PLY && !limits_.depth && !limits_.nodes) break;
```

Under a clock or `movetime`, any mate score ends the iterative deepening.
It was added so a won game saves time; `4e2d27f` then excused `go depth`
and `go nodes`, so the code path is skipped by **every node-limited
measurement in the project**: all the playouts, the SPRTs, datagen and bench.

**Why it draws (read from the code and the logs, then tested below):** a
hash entry from an earlier search gives a mate score after one iteration, so
the engine stops at depth 1 and plays that move. Hash scores know nothing of
the game's history, and depth 1 can't see the repetition coming.

**Measured across the archive** ([`raw/g16-mate-claims.log`](../raw/g16-mate-claims.log)):
games where a side reported a forced mate for itself, and then did not win.

| conditions | side | games with a claim | then drawn | ledger |
|---|---|---|---|---|
| clock 10 s + 0.1 s | gen2 | 941 | **12** | 75 |
| 50 ms | gen2 | 936 | **8** | 74 |
| 50 ms | gen2 / gen1 | 338 / 313 | 3 / 9 | 57 |
| 60 s + 0.6 s, the rating anchor | both engines | 227 | **0** | 70–73 |
| 50 ms and clock | Classic | 39 | 0 | 74–75 |
| 100k nodes | gen2 | 938 | **0** | 77 |
| 20k nodes (SPRT) | gen2 / gen1 | 344 / 239 | 1 / 0 | 56 |
| **50 ms, patched** | gen2 | **937** | **0** | **81** |

All 32 timed draws were repetitions. The SPRT's single draw was a move-limit
game, a mate in 2 at depth 245, and not this bug.

**The test.** A copy built outside the source tree
([`raw/g16-matestop.patch`](../raw/g16-matestop.patch), `data/bin/g16_matestop`,
bench 3977846) stops on a mate only once the finished iteration is deep
enough to have seen it (`VALUE_MATE - |score| <= depth`). Same match as row
74: 8 draws became 0. With no effect, all eight falling on the stock side has
a chance of 1 in 256. gen2's score went from +526.7 ± 43.8 to **+539.0 ±
45.7** (+937 =40 −23 from +928 =52 −20): more wins, as expected, but inside
the error bars, so **the Elo is not proven by this match**.

What it leaves open: the rating anchor's games had none of these draws, so
3198 and 2800 stand. The 10 s + 0.1 s clock was not re-run (68 minutes), and
on a real clock the patch also spends time in won games that the old code
saved. Classic has too few claims to show the bug either way, and its code
path is the same.

## Method

Binary `data/bin/g14_1176c5d` (the final engine), nets gen0–gen2, one
process per configuration with both sides sharing a hash table, `ucinewgame`
per game. Stockfish 19 single-threaded, 64 MB hash, no tablebases. Rows 74
and 81 are 500 pairs from `balanced8` at 50 ms a move, 7 workers, on an idle
machine, played out, 0 illegal moves and 0 crashes.

## Files

- Tool: `testing/tablebase/` (`horizon_tablebase.cpp`, `playout.py`,
  `stockfish_check.py`, `real_games.py`, `summarise.py`, `mate_claims.py`).
- Results: `raw/g16-solve.log`, `raw/g16-stockfish-referee.log`,
  `raw/g16-grades.md`, `raw/g16-evalmap.log`, `raw/g16-mate-claims.log`,
  `raw/g16-reproduce-playouts.log`, `raw/g16-matestop.log`.
- Games and grades: `raw/g16-playouts.tar.gz` (starts, every move of every
  playout, every grade), `raw/g16-matestop-games.jsonl.gz`.
- Tables: not kept in git, since `solve` rebuilds them in 3 s (sha256
  `b88c232f…`, `548ff329…`).
