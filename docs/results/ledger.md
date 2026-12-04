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

**Game counts (+wins =draws −losses), corrected in G14.** Until G14 the
runners printed that line from the pentanomial, which can't tell a
win-and-loss pair from a double draw and splits that bucket half and half,
so it overstated draws. Rows 52–73 copied it; they now show the games as
played, recounted from the archived games files
([`raw/g14-recount.log`](raw/g14-recount.log), script `raw/g14-recount.py`).
Rows 47–48 were already counted from the games. Earlier rows have no
games files and keep what was printed. Elo, score and pentanomial never
depended on the line and are unchanged.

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
| 52 | **M12 gate, gen1**: gen1 vs gen0, **adjudicated**, 20k nodes, binary `g14_1176c5d` (bench 3977846) | SPRT [0, 5] | 490 | **+106.0 ± 24.5** (64.8%), LLR +2.95 | **accepted ✓** | 182 s (last game ended at 62 s, see notes) | 14 | games +234 =167 −89; pentanomial LL 4 LD 37 LW/DD 64 WD 90 WW 50; endings 169 adjudicated resign, 154 checkmate, 27 adjudicated draw, 73 repetition, 44 fifty-move, 16 material, 7 move limit; 0 illegal, 0 crashes. Run unattended overnight 2026-10-28 00:35:57 (`data/night-g11.sh`), recorded live beside it (fixed nodes, so no effect). The run's last 120 s are after its last game: the pool's shutdown, not play (HISTORY G11). [log](raw/g11-sprt.log), [games](raw/g11-sprt-games.jsonl.gz) |
| 53 | gen1 vs gen0, **equal time 50 ms/move** (the headline, D12) | match | 1000 | **+93.6 ± 16.2** (63.1%) | — | 895 s | 7 | games +457 =349 −194; pentanomial LL 11 LD 57 LW/DD 181 WD 160 WW 91; endings 651 checkmate, 209 repetition, 62 fifty-move, 48 material, 26 move limit, 4 stalemate; not adjudicated; nothing else ran beside it. [log](raw/g11-movetime.log), [games](raw/g11-movetime-games.jsonl.gz) |
| 54 | gen1 vs Classic (M9), 20k nodes | match | 1000 | **+497.4 ± 43.2** (94.6%) | — | 85 s | 14 | games +924 =44 −32; 956 checkmates; pentanomial LL 1 LD 1 LW/DD 30 WD 41 WW 427. gen0 under the same conditions: +347.8 ± 30.0 (row 47). [log](raw/g11-classic.log), [games](raw/g11-classic-games.jsonl.gz) |
| 55 | Classic (`g14_1176c5d`) vs **Stockfish 19** (`UCI_LimitStrength`, `UCI_Elo` 2000), **clock 5 s + 0.05 s**, adjudicated | match | 4 | no interval (2 pairs, both WW) | smoke only | 28 s | 2 | tool test of the new `--tc` clock, the multipv score fix and Stockfish as engine B (D50), not a measurement; run beside gen2 training. Games +4 =0 −0; 3 checkmate, 1 adjudicated resign; 0 illegal, 0 crashes, 0 time forfeits; mean 177 ms (Classic) and 200 ms (Stockfish) a move. 2026-10-29 (G12). [games](raw/g12-anchor-smoke-games.jsonl.gz) |
| 56 | **M12 gate, gen2**: gen2 vs gen1, **adjudicated**, 20k nodes, binary `g14_1176c5d` (bench 3977846) | SPRT [0, 5] | 1980 | **+24.4 ± 11.9** (53.5%), LLR +2.95 | **accepted ✓** | 366 s (last game ended at 246 s) | 14 | games +765 =589 −626; pentanomial LL 75 LD 183 LW/DD 389 WD 214 WW 129; endings 1143 adjudicated resign, 248 checkmate, 135 adjudicated draw, 254 repetition, 101 fifty-move, 82 material, 15 move limit, 2 stalemate; 0 illegal, 0 crashes. 2026-10-30 09:32:09 (`data/g13-gate.sh`), recorded live and watched beside it (fixed nodes, so no effect). The last 120 s are the pool's shutdown again (Known issues). [log](raw/g13-sprt.log), [games](raw/g13-sprt-games.jsonl.gz) |
| 57 | gen2 vs gen1, **equal time 50 ms/move** (the headline, D12) | match | 1000 | **+10.8 ± 15.8** (51.5%) | — | 848 s | 7 | games +335 =361 −304; pentanomial LL 35 LD 105 LW/DD 199 WD 116 WW 45; endings 639 checkmate, 213 repetition, 64 fifty-move, 75 material, 8 move limit, 1 stalemate; not adjudicated. Beside it: a cast-only clip and one Windows watch window (reads the file; 7 of 16 threads were busy). Mean depth gen2 13.88, gen1 13.64, so not a speed difference. gen1 over gen0 was +93.6 here (row 53). [log](raw/g13-movetime.log), [games](raw/g13-movetime-games.jsonl.gz) |
| 58 | gen2 vs Classic (M9), 20k nodes | match | 1000 | **+545.4 ± 50.2** (95.9%) | — | 93 s | 14 | games +946 =25 −29; 975 checkmates; pentanomial LL 0 LD 1 LW/DD 28 WD 24 WW 447. gen1 under the same conditions +497.4 ± 43.2 (row 54), gen0 +347.8 ± 30.0 (row 47). [log](raw/g13-classic.log), [games](raw/g13-classic-games.jsonl.gz) |

**Rating scout vs Stockfish 19 (G13, D50), 2026-10-30.** Every row: engine
A `g14_1176c5d`, 1 thread, 64 MB; B Stockfish 19 (`sf_19`) with
`UCI_LimitStrength` at the `UCI_Elo` shown, 1 thread, 64 MB; **clock 10 s +
0.1 s**; `balanced8` in colour-reversed pairs; referee `g14_1176c5d`;
adjudicated; 7 workers; nothing else heavy beside it. 0 illegal moves, 0
crashes and 0 time forfeits in every row. "Rating" is
`testing/anchor_rating.py`'s per-level number, on Stockfish's scale (CCRL
Blitz, **±~100 calibration error on top**, D50). Files:
`raw/g13-anchor-scout-<name>.{log,jsonl.gz}`, summary
[`raw/g13-anchor-scout-rating.txt`](raw/g13-anchor-scout-rating.txt).

| # | A vs B | type | games | Elo vs level | verdict | wall | conc. | notes |
|---|---|---|---|---|---|---|---|---|
| 59 | Classic vs SF `UCI_Elo` 2200 | match | 40 | +358.8 ± 200.6 (88.8%) → 2559 ± 201 | scout | 2 min 57 s | 7 | +35 =1 −4; LW/DD 4 WD 1 WW 15; mean 286 ms a move (SF 316) |
| 60 | Classic vs SF 2500 | match | 40 | +338.0 ± 170.6 (87.5%) → 2838 ± 171 | scout | 2 min 59 s | 7 | +34 =2 −4; mean 288 ms (SF 314) |
| 61 | Classic vs SF 2800 | match | 40 | +0.0 ± 85.1 (50.0%) → 2800 ± 85 | scout | 3 min 29 s | 7 | +15 =10 −15; LL 2 LD 4 LW/DD 8 WD 4 WW 2; mean 223 ms (SF 230) |
| 62 | Classic vs SF 3100 | match | 40 | −338.0 ± 215.0 (12.5%) → 2762 ± 215 | scout | 3 min 33 s | 7 | +2 =6 −32; mean 237 ms (SF 245) |
| 63 | **gen2** vs SF 3190 | match | 40 | −26.1 ± 79.0 (46.2%) → 3164 ± 79 | scout | 3 min 57 s | 7 | +11 =15 −14; LL 2 LD 5 LW/DD 8 WD 4 WW 1; mean 219 ms (SF 222). Same seed (1304) and openings as row 67 |
| 64 | gen2 vs SF 3100 | match | 40 | +43.7 ± 78.2 (56.2%) → 3144 ± 78 | scout | 3 min 53 s | 7 | +16 =13 −11; mean 220 ms (SF 224). Same openings as row 68 |
| 65 | gen2 vs SF 2800 | match | 40 | +407.3 ± 280.0 (91.2%) → 3207 ± 280 | scout | 3 min 1 s | 7 | +36 =1 −3; mean 286 ms (SF 303) |
| 66 | gen2 vs SF 2500 | match | 40 | no finite Elo (100%) | scout | 2 min 39 s | 7 | +40 =0 −0; too far below to place |
| 67 | ~~"nn" vs SF 3190~~ **invalid: was Classic** | match | 40 | (7.5%) | **invalid** | 3 min 26 s | 7 | +2 =2 −36. `data/g13-anchor.sh` sent `EvalMode=NNUE` before `EvalFile`; the engine refused the mode ("needs a net; set EvalFile first"), then loaded the net and kept evaluating with Classic ([probe](raw/g13-option-order.log)). Kept as a control: Classic on gen2's openings. Files `raw/g13-anchor-scout-invalid-*` |
| 68 | ~~"nn" vs SF 3100~~ **invalid: was Classic** | match | 40 | (7.5%) | **invalid** | 3 min 26 s | 7 | +1 =4 −35; as row 67 |
| 69 | ~~"nn" vs SF 2800~~ **invalid, stopped** | match | 0 | — | **invalid** | ~25 s | 7 | stopped once the cause was found, before any game ended |

Scout estimate (`anchor_rating.py`, all valid levels): **Classic about
2775** (±68 statistical), **gen2 about 3156** (±55; 2500 left out, no finite
Elo), both ±~100 calibration. Anchor levels by D50's rule (estimate ±150,
capped at 3190): Classic 2625 / 2925, gen2 3006 / 3190.

**Rating anchor vs Stockfish 19 (G13, D50), 2026-10-30.** As the scout
but **clock 60 s + 0.6 s** and 150 games (75 pairs) a level; gen2 loaded
EvalFile-first with the script's pre-flight check. 0 illegal moves, 0
crashes, 0 time forfeits in all 600 games. Files:
`raw/g13-anchor-<name>-60_0.6.{log,jsonl.gz}`, summary
[`raw/g13-anchor-rating.txt`](raw/g13-anchor-rating.txt), details (first
win/loss, think time) [`raw/g13-anchor-details.log`](raw/g13-anchor-details.log).

| # | A vs B | type | games | Elo vs level | verdict | wall | conc. | notes |
|---|---|---|---|---|---|---|---|---|
| 70 | **gen2** vs SF `UCI_Elo` 3006 | match | 150 | +200.2 ± 53.1 (76.0%) → **3206 ± 53** | anchor | 1 h 14 min | 7 | +101 =26 −23; LL 0 LD 5 LW/DD 19 WD 19 WW 32; endings 119 adjudicated resign, 5 checkmate, 10 adjudicated draw, 4 stalemate, 6 repetition; mean 1408 ms a move (SF 1439) |
| 71 | **gen2** vs SF 3190 | match | 150 | +4.6 ± 32.8 (50.7%) → **3195 ± 33** | anchor | 1 h 20 min | 7 | +44 =64 −42; LL 2 LD 15 LW/DD 41 WD 13 WW 4; mean 1247 ms (SF 1265) |
| 72 | **Classic** vs SF 2625 | match | 150 | +197.1 ± 60.8 (75.7%) → **2822 ± 61** | anchor | 1 h 5 min | 7 | +107 =13 −30; LL 3 LD 2 LW/DD 22 WD 11 WW 37; mean 1591 ms (SF 1687) |
| 73 | **Classic** vs SF 2925 | match | 150 | −141.7 ± 54.3 (30.7%) → **2783 ± 54** | anchor | 1 h 12 min | 7 | +33 =26 −91; LL 27 LD 18 LW/DD 19 WD 8 WW 3; mean 1456 ms (SF 1504) |

**Ratings (`anchor_rating.py`, both levels each): HorizonNN (gen2) about
3198 CCRL Blitz** (±28 statistical), **HorizonClassic about 2800** (±41);
both ±~100 calibration (D50). The gap, 398, against the direct
head-to-head gen2 vs Classic +545 ± 50 at 20k nodes (row 58): see
[`studies/rating-anchor.md`](studies/rating-anchor.md).

## M15 — Classic vs NN, three ways (G14, SPEC §10), 2026-10-30

Every row: A = gen2 (`g14_1176c5d` + `nets/gen2/final.hnn`, EvalFile then
EvalMode=NNUE), B = HorizonClassic (same binary, `EvalMode=Classic`), both
confirmed by the harness's new option guard; 500 pairs from `balanced8`;
referee the same binary; **played out** (not adjudicated), as rows 47/48/58;
bench 3977846. 0 illegal moves and 0 crashes in every row. Games as played
(gen2's side). NPS on the bench: Classic 3,697 knps, gen2 3,563, **1.04×**;
gen2 needs 2,241,197 nodes to Classic's 3,977,846 for the bench at depth 13
([log](raw/g14-nps.log)). Study: [`studies/comparison.md`](studies/comparison.md);
script [`raw/g14-compare.sh`](raw/g14-compare.sh).

| # | A vs B | kind | games | Elo | verdict | time | c | notes |
|---|---|---|---|---|---|---|---|---|
| 74 | gen2 vs Classic, **equal time 50 ms/move** (the headline, D12) | match | 1000 | **+526.7 ± 43.8** (95.4%) | — | 597 s | 7 | games +928 =52 −20; pentanomial LL 0 LD 1 LW/DD 21 WD 47 WW 431; endings 948 checkmate, 29 repetition, 14 fifty-move, 4 material, 4 move limit, 1 stalemate. Median depth gen2 13, Classic 12; total think 2,049 s vs 2,041 s. One Windows watch window and a cast-only clip beside it. [log](raw/g14-movetime.log), [games](raw/g14-movetime-games.jsonl.gz) |
| 75 | gen2 vs Classic, **equal time, clock 10 s + 0.1 s** | match | 1000 | **+530.7 ± 43.4** (95.5%) | — | 4102 s | 7 | games +929 =52 −19; LL 0 LD 0 LW/DD 21 WD 48 WW 431; endings 948 checkmate, 37 repetition, 9 fifty-move, 5 material, 1 move limit; **0 time forfeits**; median depth gen2 17, Classic 16, mean think 252 vs 255 ms. One watch window beside it. [log](raw/g14-clock.log), [games](raw/g14-clock-games.jsonl.gz) |
| 76 | gen2 vs Classic, equal nodes 5k | match | 1000 | +520.9 ± 48.2 (95.2%) | — | 41 s | 14 | games +938 =29 −33; LL 1 LD 1 LW/DD 31 WD 26 WW 441; 971 checkmates. [log](raw/g14-nodes5k.log), [games](raw/g14-nodes5k-games.jsonl.gz) |
| 77 | gen2 vs Classic, equal nodes 100k | match | 1000 | +545.4 ± 46.5 (95.9%) | — | 403 s | 14 | games +938 =41 −21; LL 0 LD 0 LW/DD 22 WD 39 WW 439; 959 checkmates; mean think 54.2 vs 47.5 ms (1.14×). Same Elo as row 58 (20k) by coincidence; different pentanomials. [log](raw/g14-nodes100k.log), [games](raw/g14-nodes100k-games.jsonl.gz) |
| 78 | gen2 vs Classic, **equal depth 6** (diagnostic, SPEC §10) | match | 1000 | +431.5 ± 35.6 (92.3%) | — | 31 s | 14 | games +898 =50 −52; LL 0 LD 1 LW/DD 52 WD 47 WW 400; total think gen2 166 s, Classic 179 s. [log](raw/g14-depth6.log), [games](raw/g14-depth6-games.jsonl.gz) |
| 79 | gen2 vs Classic, equal depth 8 (diagnostic) | match | 1000 | +489.1 ± 40.4 (94.3%) | — | 59 s | 14 | games +919 =49 −32; LL 0 LD 1 LW/DD 31 WD 48 WW 420; think 319 s vs 380 s. [log](raw/g14-depth8.log), [games](raw/g14-depth8-games.jsonl.gz) |
| 80 | gen2 vs Classic, equal depth 10 (diagnostic) | match | 1000 | +453.4 ± 38.9 (93.2%) | — | 138 s | 14 | games +908 =47 −45; LL 0 LD 4 LW/DD 42 WD 41 WW 413; think 756 s vs 1,011 s: at equal depth Classic gets the bigger tree, so this is the *lowest* of the three answers. [log](raw/g14-depth10.log), [games](raw/g14-depth10-games.jsonl.gz) |
| 81 | gen2 vs Classic, **50 ms/move, mate stop patched** (diagnostic, G16, D55; a copy then, the engine's binary since `548f538`) | match | 1000 | +539.0 ± 45.7 (95.7%) | — | 592 s | 7 | games +937 =40 −23; pentanomial LL 0 LD 0 LW/DD 23 WD 40 WW 437; endings 960 checkmate, 24 repetition, 6 fifty-move, 6 material, 4 move limit. Same match as row 74, binary `data/bin/g16_matestop` ([patch](raw/g16-matestop.patch), bench 3977846) on both sides. **Corrected in G16b: not the same conditions, and not the "idle machine" first written here.** The laptop was on battery and in Modern Standby ([power history](raw/g16b-power-history.log)); gen2's mean depth on ordinary moves is 10.79 against row 74's 11.58, stepping down at about 15:20 ([by time](raw/g16b-depth-by-time.log)). Row 85 replaces it. **gen2 claimed mate and then drew: 8 → 0** (936 → 937 claiming games); Elo change inside the error bars. [log](raw/g16-matestop.log), [games](raw/g16-matestop-games.jsonl.gz) |
| 82 | gen2 vs Classic, 50 ms/move, stock `g14_1176c5d` (probe, G16b: why was row 81 shallow?) | match | 200 | +552.1 ± 115.9 (96.0%) | — | 118 s | 7 | games +188 =8 −4; 100 pairs, mains, run back to back with 83 and 84. Mean depth on ordinary moves gen2 11.54, Classic 10.87. Claim then draw 0; shallow claims 961. [log](raw/g16b-probe-stock1.log), [games](raw/g16b-probe-stock1-games.jsonl.gz) |
| 83 | gen2 vs Classic, 50 ms/move, patched `g16_matestop` (probe, G16b) | match | 200 | +494.0 ± 107.4 (94.5%) | — | 126 s | 7 | games +185 =8 −7. Mean depth gen2 11.52, Classic 10.90: the binary is not why row 81 was shallow. Claim then draw 0; shallow claims 185. [log](raw/g16b-probe-patched.log), [games](raw/g16b-probe-patched-games.jsonl.gz) |
| 84 | gen2 vs Classic, 50 ms/move, stock `g14_1176c5d` again (probe, G16b) | match | 200 | +603.9 ± 130.2 (97.0%) | — | 125 s | 7 | games +190 =8 −2. Mean depth gen2 11.52, Classic 10.88. Claim then draw 0; shallow claims 935. Rows 82–84 differ by noise (±108 to ±130). [log](raw/g16b-probe-stock2.log), [games](raw/g16b-probe-stock2-games.jsonl.gz) |
| 85 | gen2 vs Classic, **equal time 50 ms/move, the fixed engine** (the headline, D12, D55) | match | 1000 | **+541.1 ± 47.7** (95.8%) | — | 596 s | 7 | games +940 =35 −25; pentanomial LL 0 LD 1 LW/DD 24 WD 34 WW 441; endings 965 checkmate, 19 repetition, 9 fifty-move, 3 material, 3 move limit, 1 stalemate. Binary `data/bin/g16b_548f538` (bench 3977846), byte-identical to `g16_matestop`. Mains, load 7 throughout. Median depth gen2 13, Classic 12; total think 2,042 s vs 2,029 s. **Claim then draw 0** (row 74: 8); the 965 shallow claims are all mates in 1. Against row 74 (+526.7 ± 43.8) the Elo change is inside the error bars. One watch window beside it. [log](raw/g16b-movetime.log), [games](raw/g16b-movetime-games.jsonl.gz) |
| 86 | gen2 vs Classic, **equal time, clock 10 s + 0.1 s, the fixed engine** (D55) | match | 1000 | **+552.1 ± 46.0** (96.0%) | — | 4171 s | 7 | games +934 =52 −14; pentanomial LL 0 LD 1 LW/DD 15 WD 47 WW 437; endings 948 checkmate, 28 repetition, 9 fifty-move, 9 material, 6 move limit; **0 time forfeits**; median depth gen2 17, Classic 16, mean think 249 vs 252 ms (row 75: 252 vs 255), longest 2.39 s. **Claim then draw 0** (row 75: 12); the 948 shallow claims are all mates in 1. Against row 75 (+530.7 ± 43.4) inside the error bars. Mains, two watch windows beside it. [log](raw/g16b-clock.log), [games](raw/g16b-clock-games.jsonl.gz) |
| 87 | gen2 `g23_3869e8e` (an aborted iteration's best move is played, D59) vs gen2 `g16b_548f538`, **clock 60 s + 0.6 s** (no-regression check, G23) | match | 300 | **+33.7 ± 21.9** (54.8%) | pass: a gain, not only no regression | 8398 s | 7 | games +88 =153 −59; pentanomial LL 1 LD 25 LW/DD 74 WD 44 WW 6; endings 147 adjudicated resign, 76 adjudicated draw, 58 repetition, 13 fifty-move, 5 material, 1 move limit; **0 time forfeits**, 0 illegal, 0 crashes. Both bench 3977846 (the fix changes no fixed-depth search). NN gen2 both sides, Hash 64, balanced8, seed 2300, adjudicated. Mains, load 0.6 at the start. **Same clock use on both sides**: mean think 1,433 vs 1,432 ms, total 28,919 vs 28,918 s, longest 13.4 vs 12.9 s, 69–74% of moves from own move 61 on ended on the hard limit, on both sides ([profile](raw/g23-time-profile-match.log)); the Elo comes from what is played when the clock cuts an iteration off, not from more time. Mean reported depth 22.27 vs 22.24 (g23 reports the aborted depth when it plays from it, so depth is not comparable to the decimal). Self-play between two builds of one engine; a gauntlet would show a smaller gain (row 70's anchor predates the fix). Clip `g23-timed-replay` (the live one shows only the waiting screen). [log](raw/g23-timed.log), [games](raw/g23-timed-games.jsonl.gz) |
| 88 | HorizonClassic on **WAC** (300, revised), `g23_3869e8e`, 1 s and 5 s a position (G23; M5's gate > 250) | suite | 300 positions | **286 / 300** at 1 s, **295 / 300** at 5 s | pass (M5's bar, set for the M5 engine, which was not run) | 1 s set 233 s, 5 s set 1118 s (4 runs side by side) | 4 | `horizon epd`, Classic, 64 MB hash, fresh hash per position, 1 thread; mean depth 19.0 / 21.7; 1 s → 5 s gained 9, lost 0. Mains. [1 s](raw/g23-epd-classic-wac-1000.log), [5 s](raw/g23-epd-classic-wac-5000.log), [compare](raw/g23-epd-compare-wac.log), `studies/tactics-suites.md` |
| 89 | HorizonNN gen2 on **WAC**, the same | suite | 300 positions | **289 / 300** at 1 s, **294 / 300** at 5 s | pass | (with row 88) | 4 | mean depth 19.1 / 21.9; 1 s → 5 s gained 5, lost 0. Against row 88: 4 vs 7 positions only one engine solves at 1 s, 5 vs 4 at 5 s: level. [1 s](raw/g23-epd-nn-wac-1000.log), [5 s](raw/g23-epd-nn-wac-5000.log) |
| 90 | HorizonClassic on **ERET** (111), `g23_3869e8e`, 1 s and 5 s | suite | 111 positions | **18 / 111** at 1 s, **26 / 111** at 5 s | — | (with row 88) | 4 | mean depth 19.1 / 23.1; takes both poisoned pawns (ERET 028, 092) at both times, which Stockfish 19 rates −2.42 and −6.37 ([referee](raw/g23-poisoned-pawns.log)). [1 s](raw/g23-epd-classic-eret-1000.log), [5 s](raw/g23-epd-classic-eret-5000.log), [compare](raw/g23-epd-compare-eret.log) |
| 91 | HorizonNN gen2 on **ERET**, the same | suite | 111 positions | **56 / 111** at 1 s, **65 / 111** at 5 s | — | (with row 88) | 4 | mean depth 20.3 / 24.4; 48 positions only it solves at 5 s, 9 only Classic; 7/7 development and 5/8 king attack positions at 5 s (Classic 1/7 and 1/8). [1 s](raw/g23-epd-nn-eret-1000.log), [5 s](raw/g23-epd-nn-eret-5000.log) |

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
| gen1 → gen2 (Lichess + gen1 self-play, λ 0.7) | +24 (equal nodes, SPRT), +11 ± 16 (equal time, not significant) | rows 56, 57 |

Measured directly, gen1 vs Classic is +497 ± 43 (row 54); the chain gives
+348 + 106 = +454, inside that interval. gen2 vs Classic is +545 ± 50
(row 58); the chain gives +454 + 24 = +478, inside it too.

## On a public scale (G13)

| engine | CCRL Blitz (via Stockfish 19 `UCI_Elo`, 60 s + 0.6 s) | measured by |
|---|---|---|
| HorizonClassic (M9) | **about 2800** ± 41 (± ~100 calibration) | rows 72, 73 |
| HorizonNN gen2 | **about 3198** ± 28 (± ~100 calibration) | rows 70, 71 |

The anchored gap (398) is smaller than the direct gen2 vs Classic match
(+545 ± 50, row 58), at different conditions (20k nodes there, a clock
here). G14 measured the direct gap at equal time too: +526.7 ± 43.8 at
50 ms a move and +530.7 ± 43.4 at 10 s + 0.1 s (rows 74–75), and the fixed
engine +541.1 ± 47.7 and +552.1 ± 46.0 (rows 85–86). The usual explanation is that engines sharing a search exaggerate
each other's differences; one data point here, not a test of it.
