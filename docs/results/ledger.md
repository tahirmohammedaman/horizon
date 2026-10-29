# Elo ledger

Every match and SPRT in the project, in the order they were run. Conditions
are those in [README § Method](README.md#method--how-every-number-here-was-produced)
unless the row says otherwise: 20,000 nodes/move, balanced8 book, paired
openings, 95% intervals, **0 illegal moves and 0 crashes** in every row.
Games are played out unless a row says **adjudicated** (`--adjudicate`,
from row 51, D44): resign once both engines' last 5 scores give one side
≥ 1000 cp, draw after move 40 once both engines' last 8 are within ±10 cp.

Columns: **A vs B** is what was compared (A's gain over B). **Kind:** `match`
(fixed length) or `SPRT [lo, hi]`. **Time** is wall clock for the whole run
and **c** the number of concurrent game pairs, where recorded ("—" = not
recorded). Raw output for most rows is in [`raw/`](raw/).

## M3–M5 — search (2026-09-19)

| # | A vs B | kind | games | Elo | verdict | time | notes |
|---|---|---|---|---|---|---|---|
| 1 | M4 vs M3 | match | 1000 | **+248 ± 23** (80.7%) | — | — | after the threefold-repetition fix; +91 before it (draws adjudicated one move early) |
| 2 | M4 vs M3, equal time 100 ms/move | match | 600 | +89 ± 17 | — | — | taken *before* the threefold fix, so deflated; owed a re-run |
| 3 | M5 vs M4 | match | 800 | **+350 ± 33** (88.2%) | — | — | |
| 4 | late move pruning on vs off | match | 500 | +87 ± 28 | — | — | M5 ablation, one binary, one option changed ([study](studies/m5-search-ablation.md)) |
| 5 | reverse futility on vs off | match | 500 | +64 ± 27 | — | — | " |
| 6 | null-move pruning on vs off | match | 500 | +40 ± 28 | — | — | " |
| 7 | futility on vs off | match | 500 | +13 ± 27 | — | — | " |
| 8 | LMR on vs off | match | 500 | −12 ± 27 | — | — | " |

Rows 4–8 ran on a tune build that was accidentally compiled **without
optimisation** (11.6× slower than Release, D27). At fixed nodes the Elo is
unaffected; the wall time was about 12× what it needed to be.

## M6 — the harness (2026-09-19)

| # | A vs B | kind | games | Elo | verdict | time | notes |
|---|---|---|---|---|---|---|---|
| 9 | identical engines (self-play check) | match | 1400 | −0 ± 16 (50.0%) | — | — | harness sanity: colour-balanced pairs against an identical opponent must give 50% |
| 10 | null-move pruning on vs off | SPRT [0, 5] | 1276 | **+46.3 ± 16.9** | ACCEPTED, LLR +2.95 | — | the first real SPRT; pentanomial LL 58 LD 112 LW/DD 206 WD 127 WW 135 |

Throughput after M6: a 500-game A/B went from ~20 min to ~3 min (0.42 → 2.8
games/s) — 10 workers plus the optimisation fix.

## M7 — HorizonClassic v1 (2026-09-20)

Each term against the build before it ([study](studies/m7-classic-eval.md)).

| # | A vs B | kind | games | Elo | verdict | time | bench 13 |
|---|---|---|---|---|---|---|---|
| 11 | + tapered eval, piece-square tables | SPRT [0, 5] | 418 | **+337.1 ± 45.5** | ACCEPTED | — | 4,021,308 |
| 12 | + mobility, bishop pair, rook files, outposts | SPRT [0, 5] | 468 | **+147.9 ± 29.1** | ACCEPTED | — | 3,198,583 |
| 13 | + pawn structure, pawn hash | SPRT [0, 5] | 1526 | **+44.6 ± 16.5** | ACCEPTED | — | 3,182,990 |
| 14 | + king safety, shelter, storm — **first attempt** | — | — | −255 ± 40 | — | — | two bugs (D30), see [bugs](studies/bugs-found-by-playing.md) |
| 15 | + king safety, shelter, storm — fixed | SPRT [0, 5] | 1212 | **+50.5 ± 17.6** | ACCEPTED | — | 3,185,951 |
| 16 | **M7 gate**: M7 vs M5 material-only | SPRT [250, 300] | 120 | — | ACCEPTED | — | all 120 games checkmate |
| 17 | M7 vs M5 material-only | match | 1000 | **+457.5 ± 40.0** (93.3%) | gate asked +250 | 107 s | 970 checkmate; pentanomial LL 1 LD 0 LW/DD 50 WD 30 WW 419 |

## M9 — Texel, first fits on `quiet-gen0/1` (2026-09-20 … 21)

Each fit is a candidate binary against the untuned engine
([study](studies/m9-tuning.md)).

| # | A vs B | kind | games | Elo | time | notes |
|---|---|---|---|---|---|---|
| 18 | first Texel fit (Adam, no support floor) | match | — | **−199 ± 38** | — | sparse weights fitted to noise (D33) |
| 19 | support-weighted, early-stopped fit (`tuned-gen1.h`) | match | — | −22 ± 25 | — | |
| 20 | same, piece-square half only | match | — | −26 | — | |
| 21 | table means held (`tuned-gen2.h`), full strength | match | — | −26.5 ± 29 | — | |
| 22 | `tuned-gen2.h` at **half strength** (`--shrink 0.5`) | match | 400 | **+59.6 ± 32.9** | — | the first positive fit |
| 23 | same, re-measured | match | 800 | **+49.0 ± 21.7** | — | shrink sweep around it "all positive, ~+50, peaking near half" (per-point numbers not recorded) |
| 24 | L2 prior 7e-9, full strength | match | 800 | +26.5 ± 20.8 | — | a prior does worse than a uniform shrink (D37) |
| 25 | L2 prior 2e-8, full strength | match | 800 | +29.2 ± 21.1 | — | |

## Quiet checks in quiescence (2026-09-21)

| # | A vs B | kind | games | Elo | verdict | time | notes |
|---|---|---|---|---|---|---|---|
| 26 | quiet checks at qs ply 0, on vs off | SPRT [0, 5] | 7252 | **+9.8 ± 6.9** | ACCEPTED, LLR +2.98 | 10,026 s | ran alongside `quiet-gen2` datagen, hence the time; bench 3,185,951 → 3,035,223 |

## M9 — refit on `quiet-gen2`, SPSA, first gate (2026-09-21)

All against a fresh baseline built from `ce48607` (quiet checks in, untuned
tables). 14 workers.

| # | A vs B | kind | games | Elo | verdict | time | notes |
|---|---|---|---|---|---|---|---|
| 27 | gen3 fit, full strength | match | 800 | −26.5 ± 21.7 | — | 93 s | 4.4× the data, same answer as gen1 → bias, not variance |
| 28 | gen3 fit, shrink 0.75 | match | 800 | +28.7 ± 20.6 | — | 98 s | |
| 29 | gen3 fit, shrink 0.5 | match | 800 | +42.8 ± 21.3 | — | 98 s | |
| 30 | gen3 fit, shrink 0.5 | SPRT [0, 5] | 1552 | **+38.0 ± 15.1** | ACCEPTED | 188 s | applied as `e345f56`; bench → 3,294,407 |
| 31 | SPSA proposal (3 of 46 params moved) vs current | SPRT [0, 5] | 5558 | −6.7 ± 7.7 | REJECTED | 701 s | not applied (D34) |
| 32 | **M9 gate, attempt 1**: `e345f56` vs `ce48607` | SPRT [100, 105] | 932 | +38.2 ± 19.8 | REJECTED | 112 s | |
| 33 | same | match | 1000 | +36.6 ± 18.8 (55.2%) | — | 119 s | 813 of 1000 checkmate |
| 34 | futility on vs off, re-measured on a Release binary | match | 500 | 50.0% exactly | **invalid** | 57 s | tunables are not UCI options outside `HORIZON_TUNE`, so "off" was a no-op; caught by the signature (exactly 50%, all pairs LW/DD) |
| 35 | LMR on vs off, same mistake | match | 500 | 50.0% exactly | **invalid** | 68 s | " |
| 36 | futility on vs off, `HORIZON_TUNE` build | match | 500 | +14.6 ± 25.8 | — | 65 s | M5: +13 ± 27 |
| 37 | LMR on vs off, `HORIZON_TUNE` build | match | 500 | +30.7 ± 26.7 | — | 70 s | M5: −12 ± 27 |

## M9 — closing the gate (2026-09-21, evening)

Raw summaries: [`raw/2026-09-21-m9-close-summaries.txt`](raw/2026-09-21-m9-close-summaries.txt).

| # | A vs B | kind | games | Elo | verdict | time | c | notes |
|---|---|---|---|---|---|---|---|---|
| 38 | LMR on vs off (`e345f56` tune build) | SPRT [0, 5] | 1630 | **+35.3 ± 14.6** | ACCEPTED, LLR +2.96 | 384 s | 8 | M5 prediction confirmed |
| 39 | fitted `Storm[1]`/`Storm[2]`/`Shelter[6]` vs hand values | SPRT [0, 5] | 8726 | **+8.1 ± 6.0** | ACCEPTED | ≈2,320 s | 7 | the "anomaly" was right (D39) |
| 40 | + threats (`960761c`) vs `e345f56` | SPRT [0, 5] | 1148 | **+53.4 ± 18.0** | ACCEPTED, LLR +2.95 | 269 s | 8 | bench → 3,329,130 |
| 41 | futility on vs off (`e345f56` tune build) | SPRT [0, 5] | 7142 | **+9.3 ± 6.7** | ACCEPTED, LLR +2.95 | 1,667 s | 8 | M5 prediction confirmed |
| 42 | **M9 gate, attempt 2**: `960761c` vs `ce48607` | SPRT [100, 105] | 2326 | +78.4 ± 12.4 | REJECTED | — | 8 | |
| 43 | + passed-pawn king proximity, free stop square (`4e02c9e`) vs `960761c` | SPRT [0, 5] | 1322 | **+41.7 ± 15.8** | ACCEPTED, LLR +2.95 | — | 8 | bench → 3,977,846 |
| 44 | **M9 gate, attempt 3**: `4e02c9e` vs `ce48607` | SPRT [100, 105] | 5810 | **+112.6 ± 8.1** (65.7%) | **ACCEPTED**, LLR +2.95 | — | 15 | 4750-game checkpoint at 578 s |
| 45 | `4e02c9e` vs `ce48607`, **equal time 50 ms/move** | match | 600 | **+94.3 ± 24.9** (63.2%) | — | 376 s | 8 | new terms cost ~7% NPS; the gain survives |

## G14 bring-up (2026-10-22)

New machine: Ryzen 9 7940HS, WSL2 Fedora 43, `processors=14`. Raw:
[`raw/g14-g2-throughput.log`](raw/g14-g2-throughput.log).

| # | A vs B | kind | games | Elo | verdict | time | c | notes |
|---|---|---|---|---|---|---|---|---|
| 46 | `c4b7c80` vs itself (G14 Release, bench 3,977,846) | match | 500 | 50.0% exactly | sanity ✓ | 52 s | 14 | throughput check: **9.6 games/s**. All 250 pairs LW/DD, as an identical deterministic pair must be; 362 checkmates |

## M11 — gen0 plays (2026-10-23)

One binary, `data/bin/g14_5d599f9` (G14 Release at `5d599f9`, bench
3,977,846), both sides. **gen0** = `EvalFile=nets/gen0/final.hnn` (sha256
`08fe7d94…ac07`) + `EvalMode=NNUE`, AVX-512 path; **Classic** = no options
(the M9 evaluation). Only the evaluation differs. Raw:
[`raw/g6-gate-matches.log`](raw/g6-gate-matches.log),
[`raw/g6-sanity.log`](raw/g6-sanity.log); every game of rows 47–48 in
`raw/g6-{nodes,movetime}-games.jsonl.gz`. Study: [gen0](studies/gen0.md).

| # | A vs B | kind | games | Elo | verdict | time | c | notes |
|---|---|---|---|---|---|---|---|---|
| 47 | **M11 gate**: gen0 vs Classic | match | 1000 | **+347.8 ± 30.0** (88.1%) | gate ✓ | 100 s | 14 | games +840 =82 −78; 918 checkmates, 32 move-limit draws |
| 48 | gen0 vs Classic, **equal time 50 ms/move** | match | 1000 | **+365.9 ± 29.9** (89.1%) | — | 697 s | 7 | games +848 =87 −65; NPS is equal (1.01×), so equal time ≈ equal nodes |
| 49 | gen0 vs itself | match | 500 | 50.0% exactly | sanity ✓ | 84 s | 14 | all 250 pairs LW/DD: NNUE play is deterministic and the options reach both sides |
| 50 | Classic vs gen0 (row 47 with sides swapped) | match | 500 | −352.8 ± 43.2 (11.6%) | sanity ✓ | 56 s | 14 | mirrors row 47: no A/B asymmetry in the harness |

## M12 — gen1 (2026-10-23 …)

| # | A vs B | kind | games | Elo | verdict | time | c | notes |
|---|---|---|---|---|---|---|---|---|
| 51 | G14 Release vs `g14_1176c5d` (the same engine), **adjudicated**, 3,000 nodes | SPRT [0, 5] | 8 | no interval (4 pairs, all LW/DD) | smoke only | 4 s | 2 | tool test of `run_sprt.py --adjudicate --games`, not a measurement; run beside the gen1 datagen. Games +3 =2 −3; endings 4 adjudicated resign, 2 checkmate, 2 fifty-move. [raw](raw/g9-sprt-smoke.log) |
| 52 | **M12 gate, gen1**: gen1 vs gen0, **adjudicated**, 20k nodes, binary `g14_1176c5d` (bench 3977846) | SPRT [0, 5] | 490 | **+106.0 ± 24.5** (64.8%), LLR +2.95 | **accepted ✓** | 182 s (last game ended at 62 s, see notes) | 14 | games +222 =191 −77; pentanomial LL 4 LD 37 LW/DD 64 WD 90 WW 50; endings 169 adjudicated resign, 154 checkmate, 27 adjudicated draw, 73 repetition, 44 fifty-move, 16 material, 7 move limit; 0 illegal, 0 crashes. Run unattended overnight 2026-10-28 00:35:57 (`data/night-g11.sh`), recorded live beside it (fixed nodes, so no effect). The run's last 120 s are after its last game: the pool's shutdown, not play (HISTORY G11). [log](raw/g11-sprt.log), [games](raw/g11-sprt-games.jsonl.gz) |
| 53 | gen1 vs gen0, **equal time 50 ms/move** (the headline, D12) | match | 1000 | **+93.6 ± 16.2** (63.1%) | — | 895 s | 7 | games +432 =399 −169; pentanomial LL 11 LD 57 LW/DD 181 WD 160 WW 91; endings 651 checkmate, 209 repetition, 62 fifty-move, 48 material, 26 move limit, 4 stalemate; not adjudicated; nothing else ran beside it. [log](raw/g11-movetime.log), [games](raw/g11-movetime-games.jsonl.gz) |
| 54 | gen1 vs Classic (M9), 20k nodes | match | 1000 | **+497.4 ± 43.2** (94.6%) | — | 85 s | 14 | games +910 =72 −18; 956 checkmates; pentanomial LL 1 LD 1 LW/DD 30 WD 41 WW 427. gen0 under the same conditions: +347.8 ± 30.0 (row 47). [log](raw/g11-classic.log), [games](raw/g11-classic-games.jsonl.gz) |
| 55 | Classic (`g14_1176c5d`) vs **Stockfish 19** (`UCI_LimitStrength`, `UCI_Elo` 2000), **clock 5 s + 0.05 s**, adjudicated | match | 4 | no interval (2 pairs, both WW) | smoke only | 28 s | 2 | tool test of the new `--tc` clock, the multipv score fix and Stockfish as engine B (D50), not a measurement; run beside gen2 training. Games +4 =0 −0; 3 checkmate, 1 adjudicated resign; 0 illegal, 0 crashes, 0 time forfeits; mean 177 ms (Classic) and 200 ms (Stockfish) a move. 2026-10-29 (G12). [games](raw/g12-anchor-smoke-games.jsonl.gz) |

---

## Cumulative, Classic lineage

Chained point estimates, each measured against the build before it; they do
not add exactly (interaction, and each has its own interval), but they show
where the strength came from.

| step | Elo over previous | measured by |
|---|---|---|
| M3 → M4 (TT, PVS, aspiration, ordering) | +248 | row 1 |
| M4 → M5 (Tier 2 pruning) | +350 | row 3 |
| M5 → M7 (handcrafted eval) | +457 | row 17 |
| M7 → `ce48607` (quiet checks) | +10 | row 26 |
| `ce48607` → M9 (Texel + threats + passed pawns) | +113 | row 44 |

## NN lineage

| step | Elo over previous | measured by |
|---|---|---|
| M9 Classic → gen0 (same search, NNUE eval) | +348 (equal nodes), +366 (equal time) | rows 47, 48 |
| gen0 → gen1 (Lichess + gen0 self-play, λ 0.7) | +106 (equal nodes, SPRT), +94 (equal time) | rows 52, 53 |

Measured directly, gen1 vs Classic is +497 ± 43 (row 54); the chain gives
+348 + 106 = +454, inside that interval.
