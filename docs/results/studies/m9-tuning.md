# Study: tuning a handcrafted evaluation — Texel, SPSA, and where the Elo actually was

**Goal (M9 gate):** +100 Elo over the untuned engine, SPRT-verified, so that
HorizonClassic is a fair baseline for the NNUE engine.

**Outcome:** met — **+112.6 ± 8.1 Elo**, SPRT [100, 105] accepted over 5810
games; +94.3 ± 24.9 at equal time. But only about a third of that came from
tuning. The tuners reached a ceiling at +37; the rest came from two
evaluation terms the tuners had no way to discover.

Split of labour (D29): **tables** (piece-square tables, mobility curves,
passed/connected pawn curves, king-attack weights, shelter and storm — 948
integers in 20 tables) are Texel's; **scalars** in `params.h` are SPSA's.
Neither tuner writes into the source: each proposes, and an SPRT decides
(D34).

---

## Part 1 — Texel

Texel tuning fits the evaluation to game outcomes: minimise the squared
error between `sigmoid(K · eval)` and the result, over quiet positions from
self-play ([datasets](../datasets.md)). The evaluation is linear in its
table weights, so coefficients are extracted once (numerically, then
verified: 300 positions, mean error 0.257 cp, worst 1.0 cp — linear to within
the evaluation's one truncation) and the fit is then pure arithmetic.

### 1a. The first fit lost 199 Elo

Adam, 300 epochs, 1.18M positions (`quiet-gen0`): error 0.106107 → 0.096697
(−8.9%), smooth the whole way. In games: **−199 ± 38 Elo**.

The fitted tables looked like plausible columns of numbers, but:

| weight | hand-authored | fitted | fires in |
|---|---|---|---|
| `Storm[1]` — enemy pawn on our second rank | −20 | **+191** | rarely |
| `Shelter[6]` — our pawn six ranks up | −13 | **+166** | rarely |
| `Connected[6]` | 50 | **+295** | rarely |

Adam normalises each parameter's step by its own gradient magnitude. A
weight that fires in a hundred positions has a tiny gradient *because the
evidence is tiny*; Adam divides that out and moves it as fast as a weight
seen in every position. After 300 epochs it has gone wherever those hundred
positions pointed. (D33)

**Fix:** count each weight's support; hold anything under `--min-support`
at its hand value; scale every other step by √support; stop on a held-out
split taken by game. Result: **−22 ± 25** — no longer a disaster, still not
a gain. Holding the table *means* fixed (so a fit cannot quietly move
material into the piece-square tables) gave −26.5 ± 29 — the same.

### 1b. The fit points the right way and goes too far

Applying the same fit at **half strength** (`--shrink 0.5`) turned it
positive: **+59.6 ± 32.9** (400 games), **+49.0 ± 21.7** (800 games). A sweep
of shrink factors was "all positive, ~+50, peaking near half" (per-point
numbers were not recorded).

Is that overshoot variance (too little data per weight) or bias (the
proxy's optimum is not the game's optimum)? Two tests:

**An L2 prior** toward the hand values, which restrains poorly-supported
weights most and well-supported ones least:

| `--prior` | share of held-out error reduction kept | Elo (800 games) |
|---|---|---|
| 1.2e-4, 3e-5 | froze the fit by epoch 10 | — |
| 8e-7, 2e-7 | barely moved | — |
| 2e-8 | 60% | +29.2 ± 21.1 |
| 7e-9 | 72% | +26.5 ± 20.8 |
| (uniform shrink 0.5) | | **+49.0 ± 21.7** |

(The prior multiplies `θ − θ₀` and is added to a mean-squared-error
gradient, so useful values are ~1e-8.) The prior did *worse* than a uniform
shrink — the overshoot is in the well-supported weights, which is what bias
looks like, not variance.

**4.4× the data.** Regenerated `quiet-gen2` (3.2M positions from 200k
games, 3.66 h of datagen) and refit (gen3). Against a fresh baseline:

| shrink | on gen1 (720k) | on gen2 (3.2M) |
|---|---|---|
| 1.0 (full) | −22 ± 25 | −26.5 ± 21.7 |
| 0.75 | — | +28.7 ± 20.6 |
| 0.5 | +49.0 ± 21.7 | +42.8 ± 21.3 |

Neither end moved. A variance problem shrinks with more data; this did not.
**The overshoot is bias in the Texel proxy, and the half-strength shrink is
its calibration, not a stopgap** (D37). gen3 fit: train error 0.031363 →
0.028524, holdout 0.031407 → 0.028476 over 400 epochs; 59 of 948 weights
held for low support.

**Shipped:** gen3 at half strength, SPRT ACCEPTED **+38.0 ± 15.1**, 1552
games (`bb6ba15`).

## Part 2 — SPSA

1000 iterations × 16 pairs (32,000 games), 20k nodes, 14 workers, **84
minutes**, over 46 of the 47 scalars in `params.h` (all but the quiet-checks
switch), on the build with the gen3 tables.

Three parameters moved, all by single digits (`lmr_history_divisor`
4000 → 3989, `king_danger_divisor` 160 → 166, `king_danger_max` 500 → 502).
The proposal **failed its own SPRT: −6.7 ± 7.7, 5558 games.** Not applied.
Reading: the search scalars had already been tuned feature by feature at M5
and were near a local optimum that an evaluation change did not disturb.

## Part 3 — the gate, first attempt

`bb6ba15` vs `9857234` (quiet checks in, untuned tables — so the number is
tuning alone), SPRT [100, 105]: **REJECTED, +38.2 ± 19.8** (932 games).
1000-game match: +36.6 ± 18.8.

Two datasets 4.4× apart converged on the same shrink and the same Elo:
that is a converged estimate, not a data-starved one. Texel + SPSA had
extracted what the existing features could give.

## Storm[1]: the anomaly that was not

`Storm[1]` fitted to **+191 on gen1 and +192 on gen2** — two independent
datasets, same sign flip, same size. At first (D38) this was read as a
structural artefact, perhaps collinearity with king-attack weight, and
shipped anyway because the table containing it had won its SPRT; three
table-shape tests were downgraded to warnings.

**Tested directly** (D39): the shipped build against the same build with
only `Storm[1]`, `Storm[2]` and `Shelter[6]` restored to their hand values.
**The fitted values won: +8.1 ± 6.0, 8726 games, SPRT accepted.**

The explanation was in what the feature measures. The storm term looks at
the enemy pawn nearest the king *in front of it*, so `Storm[1]` fires only
when an enemy pawn has already reached our second rank beside our king.
That pawn has passed our shelter pawns: it cannot lever a file open, it is
usually blockaded by the king itself, and it is a target. The hand-authored
table called it the worst storm; it is barely a storm at all. Stockfish's
tuned storm table carries the same sign. Two fits agreeing to within one
centipawn was never a warning — it was the data being consistent.

And the whole-position king-safety test "downstream of Storm[1]" had no
black pawns on the board at all: two queens and kings only, phase 8 of 24,
mostly endgame, where a centralised king is correct. With rooks and knights
added, every build agrees by 170+ cp and it is a hard check again.

**Lesson:** when a fitted value looks wrong, check what the feature
actually measures before reaching for a statistical explanation.

## Part 4 — where the rest of the Elo was: features

The tuner can only weight features that exist. Two standard ones did not:

| change | SPRT [0, 5] | games | bench 13 |
|---|---|---|---|
| **threats** — a piece attacked by an enemy pawn; a rook/queen by a minor; a queen by a rook; any non-pawn piece attacked and undefended (4 mg/eg pairs) | **+53.4 ± 18.0** | 1148 | 3,329,130 |
| **passed pawns** — endgame king proximity to the stop square (enemy far, own near), and a bonus when the stop square is empty and unattacked, both weighted 5r−13 from the fourth rank (4 params) | **+41.7 ± 15.8** | 1322 | 3,977,846 |

The passed-pawn bitboard had been computed in the pawn hash since M7, for
"the terms that want them" — and nothing had ever read it.

Hand-set starting values, no tuning. Both terms together cost ~7% NPS
(bench ~3.45M vs ~3.77M nodes/s on an idle machine).

## Part 5 — the gate, closed

| attempt | build | result |
|---|---|---|
| 1 | Texel fit | +38.2 ± 19.8, REJECTED (932 games) |
| 2 | + threats | +78.4 ± 12.4, REJECTED (2326 games) |
| 3 | + passed pawns | **+112.6 ± 8.1, ACCEPTED (5810 games)** |
| 3, equal time 50 ms/move | | +94.3 ± 24.9 (600 games) |

## Conclusions

1. **Texel overshoots, consistently, and a uniform half-strength shrink is
   the right correction here** — better than an L2 prior, and unchanged by
   4.4× more data. The proxy (logistic fit of static eval to game result) is
   biased relative to playing strength.
2. **Sparse weights need support-aware optimisation**; Adam's per-parameter
   normalisation throws away exactly the information that says "don't
   trust this weight".
3. **SPSA on an already hand-tuned search found nothing** worth taking.
4. **A converged tuner is a statement about the feature set.** +37 was the
   ceiling of the features; two missing terms were worth more than all the
   tuning combined.
5. **Every tuner output went through an SPRT before it was believed** — which
   is what caught the −199 fit, rejected the SPSA proposal, and vindicated
   the Storm[1] value that looked wrong.

## Open (optional) follow-ups

- Refit Texel with threats and passed-pawn terms present (the tables were
  fitted without them and may now partly double-count).
- SPSA over the 12 new scalars.
- Safe checks in king danger — the next obvious term.

Sources: [ledger](../ledger.md) rows 18–25, 27–33, 38–45; raw logs
`raw/texel*.log`, `raw/spsa-gen3.log`, `raw/sprt-*.log`,
`raw/gen3-shrink-matches.log`, `raw/2026-09-21-m9-close-summaries.txt`.
