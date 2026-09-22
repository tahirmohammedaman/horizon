# Study: building a handcrafted evaluation one SPRT at a time

**Setup.** M5 had a complete search and an evaluation that counted material
only. M7 added the handcrafted evaluation (HorizonClassic v1) as four groups
of terms, each its own SPRT against the build before it — nothing went in on
the strength of sounding right. Tapered throughout (every term has a
middlegame and an endgame value, blended by game phase; D29).

## Results

| term group | games | Elo | bench 13 |
|---|---|---|---|
| (material only) | | | 3,554,615 |
| tapered eval + piece-square tables | 418 | **+337.1 ± 45.5** | 4,021,308 |
| mobility, bishop pair, rook files, outposts | 468 | **+147.9 ± 29.1** | 3,198,583 |
| pawn structure + pawn hash | 1526 | **+44.6 ± 16.5** | 3,182,990 |
| king safety, shelter, storm | 1212 | **+50.5 ± 17.6** | 3,185,951 |

**Gate:** +250 over material-only, tested as SPRT [250, 300]; **accepted in
120 games**, all 120 ending in checkmate. Point estimate over 1000 games:
**+457.5 ± 40.0**, 93.3%, in 107 seconds (pentanomial LL 1, LD 0, LW/DD 50,
WD 30, WW 419; 970 checkmates).

## What the numbers say

- **The first term is worth more than everything after it combined.** It
  takes the engine out of a regime where nothing else is measurable: without
  piece-square tables the engine has no reason to prefer a knight on e5 to
  one on a1, so every later term would be scored in positions reached by
  accident.
- **A better evaluation makes the search cheaper.** Bench rose with the
  piece-square tables (more to distinguish) and then *fell* as the engine
  gained enough judgement to prune well — 4.02M → 3.19M nodes at the same
  depth.

## King safety went in twice

The first attempt measured **−255 ± 40 Elo**. Two bugs, neither of which
looked like one (D30):

1. **A cap reached in normal play.** Both kings' danger exceeded the cap in
   ordinary middlegames, so two values that should have largely cancelled
   were each clipped to 600, leaving a rook's worth of swing out of nothing.
   A cap is a backstop against the impossible; once it is routine it is a
   constant with a sign.
2. **An off-by-one in a rank-indexed table.** Shelter values were written
   one slot low, so a pawn directly in front of a castled king — the
   commonest arrangement on the board — scored zero. Caught by a test that
   asserts on the table rather than on a position (D31).

Also found in the same code: a `1ULL << 64` (undefined behaviour) taken
whenever the black king stood on rank 8 — i.e. in the starting position.
Caught by the mirror-symmetry test on its first run.

## Methodological finding

Three separate attempts to test an evaluation term by comparing two
positions ended up measuring something else, because moving any piece to
isolate a term changes what every other piece can reach. Tests that worked
assert on **tables**; the one whole-position test worth keeping is mirror
symmetry, because almost every colour-relative bug breaks it.

(Postscript, M9: one whole-position king-safety test that did survive was
later found to be using a queens-only position — phase 8 of 24, mostly
endgame — and began failing once the king tables were fitted. See the
[M9 study](m9-tuning.md#storm1-the-anomaly-that-was-not).)

Sources: [ledger](../ledger.md) rows 11–17.
