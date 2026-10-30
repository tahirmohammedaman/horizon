# Study: gen2, the second self-play generation (M12, part 2)

2026-10-30, G14. The question again: does a net trained on its parent's
self-play beat its parent? gen1 did by a wide margin (+106, [study](gen1.md)).
gen2 asks whether the loop keeps paying. The gate ran in one job from the
session (`data/g13-gate.sh`), 32 minutes after training ended.

## Setup

- **Binary:** `data/bin/g14_1176c5d` for both sides (bench 13 = 3,977,846,
  unchanged since G3). Only the net differs.
- **gen2:** `nets/gen2/final.hnn` (sha256 `5491c68f…72cb`), the same
  768→512×2→1 SCReLU shape, trained **from scratch** for 200 epochs on
  242.0M Lichess positions plus 192.5M of gen1's self-play
  (`data/gen2-fixed/`, D48's lone-king rule again), λ 0.7 on self-play rows
  (D49: one change from gen1, the data). 7 h 53 min on the RTX 4060, the
  fastest run yet at 726k pos/s (timeline, "gen2 training run, whole").
- **gen1:** `nets/gen1/final.hnn` (`2dcc80dc…a156`).
- **Parity:** gen2 is exact against the integer reference on scalar, AVX2
  and AVX-512 (Release, Debug, Sanitize); 11.03 cp mean and 39.40 cp max
  from fp32 (budget 15 / 60; gen1 7.73 / 28.2, gen0 10.36 / 36.53).
- **Matches:** `balanced8` openings in colour-reversed pairs, a referee
  engine on every move, every game recorded.

## Results

| measurement | result | |
|---|---|---|
| SPRT [0, 5], 20k nodes, 14 workers, adjudicated (row 56) | **+24.4 ± 11.9 Elo**, 53.5%, accepted after **1980 games** | M12 gate ✓ |
| 50 ms/move, 7 workers, 500 pairs (row 57) | **+10.8 ± 15.8 Elo**, 51.5%, +335 =361 −304 | headline (D12): not significant |
| gen2 vs Classic, 20k nodes, 500 pairs (row 58) | **+545.4 ± 50.2 Elo**, 95.9%, +946 =25 −29 | gen1 +497.4, gen0 +347.8 |

0 illegal moves and 0 crashes in all 3,980 games.

**The gain shrank fourfold.** gen0 → gen1 was +106 at 20k nodes and +94 at
50 ms; gen1 → gen2 is +24 and +11. The SPRT needed four times the games of
gen1's (1980 against 490) to separate the two, and at equal time the
interval includes zero. This is not a speed difference: both nets have the
same shape, and at 50 ms they reach the same depth (mean 13.88 for gen2,
13.64 for gen1). The gap is smaller at the deeper search (mean depth 13.9
at 50 ms against 11.5 at 20k nodes, both nets alike), as if search makes up
for part of what the better eval knows. That last part is a reading, not a measurement:
the two intervals overlap.

**Against Classic** gen2 adds about 50 to gen1's +497. The chain gen0 →
gen1 → gen2 gives +348 + 106 + 24 = +478, inside the direct +545 ± 50.

**Why the gain is small (guesses, untested):** gen2's data has the same
size, node count (5k) and recipe as gen1's; only the player changed, and
gen1's games are more decisive and shorter (103 positions a game against
129) but not deeper. The usual levers in the literature are more nodes per
position, more data, a lower λ or a bigger net (v1); D44's ablations and
the one-week plan (D50) decide which, if any, gets tried.

## What changed between the two nets

**Won endings (D48, D49).** The 223 lone-king starts from gen0's self-play,
every net and budget so far ([classes](../raw/g13-playout-classes.log)):

| engine | nodes | won | KR vs K | KQ vs K | other |
|---|---|---|---|---|---|
| Classic | 5k | 209 | 63/65 | 51/52 | 95/106 |
| gen0 | 5k | 59 | 4/65 | 17/52 | 38/106 |
| gen0 | 50k | 115 | 20/65 | 40/52 | 55/106 |
| gen1 | 5k | 163 | 38/65 | 48/52 | 77/106 |
| **gen2** | 5k | **203** | **65/65** | 50/52 | 88/106 |
| gen1 | 100k | 209 | 64/65 | 52/52 | 93/106 |
| **gen2** | 100k | **216** | 65/65 | 52/52 | 99/106 |

gen2 converts every K+R vs K at 5k nodes, which Classic does not. At 100k
nodes, a play-level budget (at G6's 3.6M nodes/s a 50 ms move is ~180k,
and the anchor's moves take ~1–2 s), both nets win
nearly all of them. D49's question ("does it convert them at play-level
budgets?") is answered yes, so its plan says the datagen rule is enough
and the 3-piece solver is not needed for strength. The choice is put to the
user at G13's close.

**The slope appeared.** G12 found gen1's eval flat across K+R vs K (398 /
404 / 373 / 403 cp as the lone king walks from the corner to the centre),
so it knew "won" but not "push the king to the edge". gen2, same probe
([log](../raw/g13-lone-king-slope.log)): **764 / 696 / 560 / 579** cp, and
K+Q vs K 1089 / 967 / 784 / 852. That's steeper than Classic's 659 → 587,
which has the slope built in by hand. A guess at why: gen2 trained on
gen1's games, in which gen1 won many of these endings (163/223 at 5k), so
its positions show the king driven to the edge with a known result. gen1
trained on gen0's games, where such endings were mostly shuffled to a draw.

**The rook habit stays gone.** The promotion probe on gen1's self-play
samples ([log](../raw/g13-promotion-probe-gen2.log)): gen2's static eval,
queen minus rook, median +248 cp, the queen lower in 3 of 22 cases; knight
+863, lower in 0 of 8.

## Games

`find_stories.py` on the SPRT and both matches:
[`raw/g13-find-stories-sprt.md`](../raw/g13-find-stories-sprt.md),
[`raw/g13-find-stories-matches.md`](../raw/g13-find-stories-matches.md).
Hand-checked write-ups are in `docs/showcase/games.md` (G13 section): an
exchange sacrifice ending in mate by a pawn's discovered check (game 859),
and one opening played twice, where gen1 mates gen2 in ten moves and gen2,
given the same chance, only draws (games 1339–1340). The replay page, with
the highlights of all three matches: [`gen2-replays.html`](gen2-replays.html)
(`testing/export_games.py`, [script](../raw/g13-replays.sh)).

## Files

- [`raw/g13-sprt.log`](../raw/g13-sprt.log), [`raw/g13-movetime.log`](../raw/g13-movetime.log),
  [`raw/g13-classic.log`](../raw/g13-classic.log); games
  `raw/g13-{sprt,movetime,classic}-games.jsonl.gz`.
- [`raw/g13-parity.log`](../raw/g13-parity.log), [`raw/g13-dump-parity.log`](../raw/g13-dump-parity.log),
  [`raw/g13-build.log`](../raw/g13-build.log).
- Playouts `raw/g13-playout-{gen2-5k,gen1-100k,gen2-100k}.log`,
  [`raw/g13-lone-king-slope.log`](../raw/g13-lone-king-slope.log),
  [`raw/g13-promotion-probe-gen2.log`](../raw/g13-promotion-probe-gen2.log).
- [`raw/g13-gen2-train.log`](../raw/g13-gen2-train.log),
  [`raw/g13-train-summary.log`](../raw/g13-train-summary.log),
  [`raw/g13-gate.sh`](../raw/g13-gate.sh), [`raw/g13-gate.log`](../raw/g13-gate.log).
