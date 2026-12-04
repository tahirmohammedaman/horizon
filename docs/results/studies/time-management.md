# Study: the twelve seconds that were thrown away (G23)

2026-12-04. At 60 s + 0.6 s, the G13 anchor games showed Horizon spending
12–15 s on single moves early in the game, five or six times its usual
think. This page explains why, describes the one-rule fix (`c0d126a`, D59) and
gives what it measured.

## The answer

> **The long thinks are the budget working as designed. The bug was what
> happened to them.** An iteration that starts inside the soft budget
> and then changes its mind can cost 6–7× the one before. It runs into the
> hard limit (a quarter of the clock, so 12–15 s on the first moves), and the
> engine then **threw the whole iteration away** and played the previous
> depth's move. Late in a game, where the clock settles near 2.45 s and the
> hard limit is only 1.17× the soft one, **62–74% of moves** from the
> engine's 61st on ended this way.

> **The fix plays the move the aborted iteration had already proved best.**
> The same clock use (mean think 1,433 vs 1,432 ms) gave **+33.7 ± 21.9
> Elo** over 300 games at 60 s + 0.6 s, gen2 against gen2 (ledger row 87).
> Bench is unchanged at 3977846, because a depth-limited search never
> aborts.

## How the clock is spent

`engine/src/search/timeman.cpp`, with the constants now in `params.h`
(D59 moved them there unchanged):

- **soft** = (clock − 20 ms) / min(movestogo, 30) + 75% of the increment. It is
  checked only *between* iterations: if it has passed, no new depth
  starts. It is extended by `instability_extension_pct` when the best move
  just changed.
- **hard** = (clock − 20 ms) / 4. It is checked *inside* the search. When it
  passes, the search unwinds at once.

At the start of a 60 s + 0.6 s game, soft is about 2.45 s and hard about
15 s, so hard/soft is about 6. As the clock falls the soft budget falls more
slowly than the hard one, because the increment holds it up. From move 60
on the clock settles near 2.45 s and hard/soft is about 1.17. The table
shows the first of the four anchor files in `raw/g23-time-profile-anchor.log`.
The other three agree: 54–58% of moves 51–60 and 62–74% of later moves ended
on the hard limit.

| own moves | median clock | ended on the hard limit | hard/soft |
|---|---|---|---|
| 1–10 | 46.8 s | 0.3% | 5.80 |
| 31–40 | 7.2 s | 14.6% | 2.57 |
| 51–60 | 2.6 s | 53.6% | 1.30 |
| 61–70 | 2.5 s | 66.6% | 1.18 |
| 71–80 | 2.5 s | 73.1% | 1.17 |

(Classic vs Stockfish `UCI_Elo` 2625, 150 games.)

## One move, replayed

The longest think in the anchor games: Classic, game 89, its first move out
of book, 14,996 ms against a hard limit of 14,995. `raw/g23-repro.py` replays
the position with the info lines kept. It uses a 40 s clock so the hard limit
is 10 s (`raw/g23-repro-abort.log`):

```
== g16b_548f538 (before)
   1380 ms  depth 20  cp 49  pv f1g2 f8e7 d2d4 d7d5
   1705 ms  depth 21  cp 48  pv f1g2 f8e7 d2d4 d7d5
   9997 ms  bestmove f1g2
== g23 (after)
   1618 ms  depth 21  cp 48  pv f1g2 f8e7 d2d4 d7d5
   9996 ms  depth 22  cp 28  pv d2d4 g7g6 d4d5 c6e7
   9996 ms  bestmove d2d4
```

Depth 21 ends at 1.7 s, inside the soft budget, so depth 22 starts. At
depth 22, f1g2 is refuted (48 → 28 or worse), d2d4 takes over and the
iteration grows to about 6.7× the nodes of depth 21. The old binary spent
8.3 s on that iteration and then played f1g2, the move it had just refuted.

## The rule now (D59)

At the root, each move that raises alpha is remembered as the
iteration's best. The previous best move is always searched first, so any
later move that raises alpha has beaten it *at the new depth*, and the
score proves it. If the iteration aborts, that move is played, with an info
line at the aborted depth. A first move that only failed low proves
nothing about the others, so the previous answer stands. The rule holds
across aspiration re-searches. Stockfish reaches the same result another
way: it sorts the partial iteration's root moves, unsearched last, and
plays the top one.

Two choices were left alone on purpose:

- **How long it thinks.** A tighter hard cap, or a rule not to start an
  iteration that can't finish, changes how the clock is spent across the
  whole game. Only an SPRT can judge that. The constants are now tunables
  (`time_hard_divisor`, `time_moves_to_go`, `time_inc_pct`, …), so it can be
  tried without a code change.
- **The soft check's place.** It is still checked only between iterations.

## What it measured

Ledger row 87: `g23_3869e8e` vs `g16b_548f538`, both gen2, 60 s + 0.6 s,
150 pairs, balanced8, concurrency 7, on mains. The time profile of both
sides comes from the same games (`raw/g23-time-profile-match.log`):

| | g23 (fix) | g16b |
|---|---|---|
| result | **+33.7 ± 21.9 Elo**, +88 =153 −59 | |
| mean think | 1,433 ms | 1,432 ms |
| total think | 28,919 s | 28,918 s |
| longest think | 13.4 s | 12.9 s |
| moves > 4× soft | 0.7% | 0.6% |
| ended on the hard limit, own moves 61–70 / 71–80 | 72.5% / 74.4% | 72.5% / 69.2% |
| time forfeits | 0 | 0 |

The time profile is the same on both sides, as it should be: the fix
changes what is played when the clock runs out, not when it runs out. So
the Elo comes from using work that was already being done.

Caveats:

- **Self-play.** Two builds of one engine. Against other engines the gain
  is usually smaller. The public-scale anchor (rows 70–73) was measured
  before the fix.
- **Not measured: how often the played move changed.** The games files keep
  one depth and score per move, not the info lines, so the share of
  hard-limit moves where the aborted iteration's move differed from the
  previous depth's is not recorded.
- **Reported depth.** After the fix, a move played from an aborted
  iteration reports that iteration's depth. The mean depths (22.27 vs
  22.24) are therefore not comparable to the decimal.
- **Other limits.** `go movetime` and `go nodes` searches end on an abort
  almost every move. Fixed-movetime matches (rows 74, 81, 85) and the
  `horizon epd` suites are affected too. The Classic vs gen2 gaps measured
  before the fix had the old rule on both sides.

## Files

- [`raw/g23-time-profile.py`](../raw/g23-time-profile.py): the profile
  script, run with FILE NAME [BASE INC]
- [`raw/g23-time-profile-anchor.log`](../raw/g23-time-profile-anchor.log):
  before, the G13 anchor games
- [`raw/g23-time-profile-match.log`](../raw/g23-time-profile-match.log):
  both sides of row 87
- [`raw/g23-repro.py`](../raw/g23-repro.py),
  [`raw/g23-repro-abort.log`](../raw/g23-repro-abort.log): game 89's
  position replayed
- [`raw/g23-timed.log`](../raw/g23-timed.log),
  [`raw/g23-timed-games.jsonl.gz`](../raw/g23-timed-games.jsonl.gz): the
  match
