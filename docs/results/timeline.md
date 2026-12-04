# Timeline and compute costs

## When things landed

From commit timestamps (UTC+3). These are when each piece was *committed*;
hands-on working time was not logged separately, so a gap between two
commits is calendar time, not effort.

| date | time | commit | milestone | what |
|---|---|---|---|---|
| 2026-09-19 | 17:06 | `27e84b2` | — | repository initialised |
| | 17:54 | `fee9353`, `66a6042` | M0, M1 | CMake/CI; bitboards, magics, zobrist |
| | 18:39 | `f11ea07` | M2 | position, movegen, FEN/SAN, perft — exact on the full suite |
| | 18:53 | `93fa300` | M3 | UCI, material eval, search, bench |
| | 20:11 | `3ec3f6a` | M4 | TT, PVS, aspiration windows, staged ordering |
| | 21:53 | `c043191` | M5 | Tier 2 pruning, reductions, continuation history |
| | 23:06 | `631d744` | M6 | pentanomial SPRT, parallel runner, test queue |
| 2026-09-20 | 01:39–02:07 | `3d6d7ad` … `99df9bf` | M7 | handcrafted evaluation, four terms, four SPRTs |
| | 05:39–06:03 | `b3dd650` … `8e44046` | M8 | FastAPI backend, web Play/Watch |
| | 06:33–06:53 | `5e659be`, `beed758` | M9 | Texel + SPSA tooling; support-weighted fits |
| 2026-09-21 | 09:56 | `1200bdd` | M9 | Texel: held means, L2 prior, `--shrink` |
| | 10:39–10:41 | `f6567ba`, `23c5fac`, `f75d28c` | M10/M11 | packed records; NNUE inference; PyTorch trainer |
| | 14:05 | `ce48607` | — | quiet checks in quiescence (the M9 gate baseline) |
| | 14:48 | `e345f56` | M9 | gen3 Texel fit applied |
| | 17:31 | `960761c` | M9 | threats term |
| | 18:00 | `bbee19f` | M9 | Storm tests corrected |
| | 18:07 | `4e02c9e` | M9 | passed-pawn terms — **M9 gate accepted shortly after** |
| 2026-09-22 | 10:27–11:04 | — | M10 | Lichess DB extracted to packed records |

**From an empty repository to a tuned handcrafted engine that clears its
M9 gate: about 49 hours of calendar time** (2026-09-19 17:06 → 2026-09-21
~18:30), on one laptop.

### Milestone status at the handover to the G14

| | gate | result |
|---|---|---|
| M0–M4 | | ☑ |
| M5 | >250/300 WAC; each feature +Elo at fixed nodes | ◐ — all five features now +Elo; WAC suite not yet run |
| M6 | 2000-game paired SPRT with Elo ± CI | ☑ |
| M7 | +250 Elo over material-only | ☑ +457.5 ± 40.0 |
| M8 | playable in a browser | ☑ |
| M9 | +100 Elo SPRT-verified | ☑ +112.6 ± 8.1 |
| M10/M11 | net trains, parity on all SIMD paths; NN plays within 10× NPS | ◐ — everything except the GPU run and the AVX-512 parity check |

---

## Compute costs

Every long-running job, what it produced, and what it took. All on the Yoga
(i7-1360P, 16 threads) unless stated.

### Self-play data generation (`horizon datagen`)

| dataset | games | nodes/move | threads | wall time | rate | positions kept |
|---|---|---|---|---|---|---|
| `quiet-gen0.epd` | 14,000 | 5,000 | 14 | 710 s (11.8 min) | 19.7 games/s | 1,181,198 (all, ~84/game) |
| `quiet-gen1.epd` | 60,000 | 4,000 | 14 | 2,231 s (37.2 min) | 26.9 games/s | 720,000 (12/game) |
| `quiet-gen2.epd` | 200,000 | 4,000 | 14 | 13,166 s (3.66 h) | 15.2 games/s | 3,199,293 (≤16/game) |

`gen2`'s lower rate is because a 7,252-game SPRT (quiet checks, 10,026 s) ran
on the same machine at the same time.

For NNUE bootstrapping, `horizon datagen --format packed --per-game 0
--nodes 5000` was measured at roughly 1.5–2k positions/s (~6M/hour).

### Texel fits (`horizon texel`)

| fit | positions | coefficient extraction | epochs | notes |
|---|---|---|---|---|
| gen0 (first) | 1,181,198 | 110.6 s | 300 | 948 weights, 20 tables, ~38 live weights/position |
| gen0b (support-weighted) | 1,181,198 | 111.4 s | 400 | 111 of 948 weights held below support 2000 |
| gen3 (shipped at half strength) | 3,199,293 (400,202 held out) | 288.6 s | 400 | 59 of 948 held; weakest fitted weight seen in 2,281 positions |

Per-epoch time was not logged. Full logs in [`raw/`](raw/).

### SPSA (`testing/run_spsa.py`)

| run | parameters | schedule | games | workers | wall time | outcome |
|---|---|---|---|---|---|---|
| 2026-09-20 | 46 | 600 iterations × 4 pairs | (4,800 planned) | 2 | log ends after iteration 1 (ETA was 112 min) | not recorded |
| 2026-09-21, gen3 | 46 | 1000 iterations × 16 pairs | 32,000 | 14 | **84 min** | 3 params moved by single digits; proposal failed its SPRT (−6.7 ± 7.7) |

### Match throughput

| when | setup | throughput |
|---|---|---|
| M5 | serial, unoptimised tune build | 500-game A/B ≈ 20 min (0.42 games/s) |
| after M6 | 10 workers, Release-optimised | 500-game A/B ≈ 3 min (2.8 games/s) |
| M7 gate | 14 workers | 1000 games in 107 s (9.3 games/s) |
| M9 | 14 workers, 20k nodes | 800 games in 93–98 s (≈8.4 games/s) |
| M9 close | 8 workers, 20k nodes | 1630 games in 384 s (4.2 games/s) |
| G14, 2026-10-22 | Ryzen 9 7940HS, WSL2, 14 workers, 20k nodes, self-play `c4b7c80` | 500 games in 52 s (**9.6 games/s**; Yoga at 14 workers ≈ 8.4) |
| G6, 2026-10-23 | 14 workers, 20k nodes, gen0 vs Classic, recording every game (`--games`) | 1000 games in 100 s (10.0 games/s) |
| G6, 2026-10-23 | 7 workers, 50 ms/move, gen0 vs Classic | 1000 games in 697 s (1.4 games/s) |
| G6, 2026-10-23 | 14 workers, 20k nodes, gen0 vs itself | 500 games in 84 s (6.0 games/s; 220 of 500 drawn, so longer games) |

### Lichess evaluation database (M10 training data)

| step | cost |
|---|---|
| download, `database.lichess.org` | 22,086,532,809 bytes. Throttled to 23–30 KB/s from the Yoga's network (~11 days projected at that rate); completed by 2026-09-22 outside that session — route and duration not recorded |
| integrity, `zstd -t` | 82 s; decompresses to 112.9 GB of JSONL |
| extraction, `train/extract_lichess.py` → `horizon pack` | **~37 min** at ~186k positions/s: 409.7M read → 242.0M packed records, 7.75 GB |

### NNUE (on the Yoga, CPU only)

| step | cost |
|---|---|
| smoke training run | 20k self-play positions, 3 short CPU epochs — time not recorded |
| feature decode (`format.features`) | 0.074 s per 16k batch ≈ 220k positions/s, single thread, under load |

### NNUE (on the G14, CUDA), 2026-10-22

Windows Python 3.12.10, `torch 2.14.1+cu130` (CUDA 13.0, cuDNN 9.24), RTX
4060 Laptop 8 GB (sm_89), driver 617.42.

| step | cost |
|---|---|
| `pip install torch` from the cu130 index | 6 min 10 s |
| GPU check, fp32 4096³ matmul | 8.23 TFLOP/s; GPU vs CPU max abs difference 8.2e-4 over 64 rows ([raw](raw/g14-cuda-check.log)) |
| smoke training, `lichess_head.bin` (15,820 train / 160 held out), 3 epochs × 20 batches × 1024, lr 1e-3 cosine, λ 0.7 | 9.3 s wall. Epoch 1: 31k pos/s (includes CUDA start-up); epochs 2–3: **208k pos/s**. Train loss 0.01503 → 0.00987, valid 0.01265 → 0.01202 ([raw](raw/g14-cuda-smoke-train.log)) |
| scan of `lichess.bin` for records with more than 32 pieces | 33 s (242M records) |
| filter pass writing the cleaned `lichess.bin` | 51 s |
| `horizon_tests -tc="nnue*"`, Release | 0.33 s |

Parity of the CUDA smoke net ([raw](raw/g14-parity-cuda-smoke.log)): the
engine equals the integer reference on 1000/1000 positions on scalar, AVX2
and AVX-512. Against fp32 it is mean 16.18 cp and max 52.1 cp, which is over
the 15 cp mean budget (see the
[groundwork study](studies/nnue-groundwork.md)).

### NNUE search speed (G6), 2026-10-23

`testing/nps.py`: the 16 bench positions to depth 13, a fresh table per
position, Classic and NNUE alternated over 3 rounds on one binary
(`g14_5d599f9`), idle machine (load 0.04). NNUE ran the AVX-512 path. Raw:
[`raw/g6-nps.log`](raw/g6-nps.log).

| mode | nodes (depth 13) | median NPS |
|---|---|---|
| Classic | 3,977,846 (= the bench signature) | 3,690 knps |
| NNUE, gen0 | 2,032,589 | 3,643 knps |

Classic/NNUE = **1.01×** (M11 allows 10×). The smoke-net figure of 1.65×
was one position on the Yoga under load, on AVX2.

### Training throughput (G4), 2026-10-22

Batch 16384, `lichess.bin`, the G14 above. The pos/s figures leave out
validation and checkpointing. The "before" rows ran **on battery**, and the
gen0 rows on AC.

| configuration | pos/s | source |
|---|---|---|
| before: decode in the loop, `.item()` every step, 2 × 300 batches | 203k, 219k; GPU 30% busy on average | [raw](raw/g4-probe-before.log), [GPU](raw/g4-probe-gpu-before.csv) |
| per-batch profile of the same loop | draw 0.8 ms, decode + copy 41.3 ms, GPU step 23.2 ms | [raw](raw/g4-profile.log) |
| GPU step alone, fixed batch (the ceiling) | 728k | [raw](raw/g4-profile.log) |
| decode alone, contiguous slices; 1/2/4/8 threads | 609k / 779k / 884k / 967k | [raw](raw/g4-decode-scaling.log) |
| decode alone; 1/2/4/8 processes | 666k / 876k / 940k / 961k | [raw](raw/g4-decode-scaling.log) |
| DataLoader workers 0 / 1 / 2 / 3 / 4 / 6, 3 × 300 batches (epochs 2–3) | 307–319k / 384k / 578–591k / **666–671k** / 656–659k / 644–648k | [raw](raw/g4-probe-workers.log) |
| decode in 1 / 2 / 3 threads instead of processes (not kept) | 351k / 552k / 622k | [raw](raw/g4-probe-threads.log) |

So `ea43a6c` gives **3.1×** (210k → 666k) with 3 workers, close to the
GPU-only ceiling. Workers 0 alone gains 1.5×, just from not syncing on every step.

### gen0 training run (G4 launch), 2026-10-22

- **Started** 2026-10-22 15:53:34 on the G14 (RTX 4060 Laptop, AC), run
  detached through the scheduled task `horizon-gen0`
  ([launcher](raw/g4-gen0.ps1)). Log: `data/gen0-train.log`.
- **Hyperparameters** ([config](raw/g4-gen0-config.json)): 768→512×2→1
  SCReLU, QA 255 / QB 64 / scale 400; **200 epochs** × 6104 batches ×
  16384 = **20.0B positions** (≈83 passes over 239.6M training records;
  131,072 held out). It was launched as 400 epochs and cut to 200 at epoch 48
  (below); AdamW lr 1e-3 → 1e-5 cosine, wd 0.01, seed 0, 3 decode
  workers. `lam` is 0.7 in the config, but every Lichess record has an
  unknown result, so λ = 1 throughout.
- **Rate** at launch: epochs 1–3 at 737k / 706k / 703k pos/s. Epochs
  4–48 ran at 657k–697k, about 2.45 min per epoch including validation and
  the checkpoint. The full-run figures are under "Finished" below.
- **Cut from 400 to 200 epochs** at the user's request after epoch 48:
  stopped 17:50:18, right after that checkpoint, and resumed 17:50:28 with
  `--epochs 200`. The cosine schedule is recomputed from the step count, so
  the learning rate stepped from 9.65e-4 (epoch 48, 400-epoch schedule) to
  8.60e-4 (epoch 49, 200-epoch schedule). Why: gen0 is replaced in M12; 400
  epochs is about 167 passes over the same data for a ~400k-parameter net;
  and the cut saves about 8 h of the laptop at its thermal limits. Valid
  loss had flattened at about 0.0043 by epoch 35, while the learning rate
  was still near its peak.
- **Thermals and memory** at epoch 43 (17:40, AC, Balanced plan): GPU 74 °C,
  62 W, 94% busy, with the driver's software thermal slowdown active (it was
  holding its temperature target); ACPI thermal zone 367 K ≈ 94 °C (CPU,
  which shares its cooling with the GPU). Available RAM was 1.1 GB: the
  7.7 GB data file stays mapped in the workers' working sets. Stopping a
  MariaDB service (2.3 GB, unrelated to Horizon) brought it to 4.0 GB.
- A first launch at 15:42 died before its first epoch with exit 0xC000013A
  (console closed or Ctrl+C) ([log](raw/g4-gen0-launch1-killed.log)). A
  scheduled console task opens in a Windows Terminal window, which ignores
  `-WindowStyle Hidden`. An empty terminal window popped up, the user closed
  it (confirmed by the user), and the run died with it. It now runs under
  `conhost --headless`, which has no window to close.
- Stop/resume was tested on the real run: stopped during epoch 4 at 16:01:04,
  restarted 16:01:12, `resumed … at epoch 4` (epoch 4: 678k pos/s, including
  worker start-up). The resumed workers draw fresh data (seeded by epoch).
- **A second stop**: `gen0.ps1 stop` at 18:35:24, during epoch 67. It was
  restarted 2026-10-23 08:51:58 (`resumed … at epoch 67`). The run was idle
  for 14 h 17 min. Why it was stopped is not recorded.
- **Finished** 2026-10-23 14:16:33: `wrote nets\gen0\final.hnn`, exit 0, all
  200 epochs ([full log](raw/g5-gen0-train.log)).
  - **Wall time:** 22 h 23 min from start to finish. Of that, **8 h 06 min
    was training**, in four runs: 7 min 30 s, 1 h 49 min 13 s, 44 min 56 s
    and 5 h 24 min 35 s. The partial epochs cut off by the two stops (epochs
    4 and 67) were redone.
  - **Positions:** 200 × 6104 × 16384 = 20.0B, plus the redone partial epochs.
  - **Rate:** 690k pos/s mean over the 200 epochs (min 657k, max 737k).
    Epochs 67–200 took 2.42 min each, including the restart.
  - **Loss curve** (every epoch is in the log). Valid stays below train
    throughout; that was not investigated.

    | epoch | train | valid | lr |
    |---|---|---|---|
    | 1 | 0.007707 | 0.004924 | 1.00e-3 |
    | 10 | 0.005753 | 0.004429 | 9.98e-4 |
    | 30 | 0.005596 | 0.004304 | 9.86e-4 |
    | 48 | 0.005570 | 0.004374 | 9.65e-4 (400-epoch schedule) |
    | 49 | 0.005539 | 0.004347 | 8.60e-4 (200-epoch schedule) |
    | 70 | 0.005486 | 0.004174 | 7.30e-4 |
    | 100 | 0.005477 | 0.004195 | 5.05e-4 |
    | 130 | 0.005405 | 0.004130 | 2.80e-4 |
    | 160 | 0.005406 | 0.003986 | 1.05e-4 |
    | 190 | 0.005414 | 0.004006 | 1.61e-5 |
    | 200 | 0.005381 | 0.003992 | 1.00e-5 |

    The best valid loss was 0.003951, at epoch 196. Valid fell from about
    0.0043 (epochs 30–60) to about 0.0040 as the learning rate decayed. Most
    of that gain came after epoch 130.
  - **Parity (G5, the M10 gate)**: `dump_parity.py` on the epoch-200
    checkpoint, 1000 positions from `lichess.bin`
    ([dump](raw/g5-dump-parity.log), [test](raw/g5-gen0-parity.log)).
    **Scalar, AVX2 and AVX-512 are all exact against the integer
    reference** (0 differing positions) on the Release, Debug and Sanitize
    builds. Against fp32 the error is **mean 10.36 cp, max 36.53 cp**, the
    same on every path, inside the budget (≤ 15 / ≤ 60). The fixture's
    `net.hnn` has the same weights as `nets/gen0/final.hnn`. Only the
    header's description string differs.

### Datagen throughput probe (G7), 2026-10-23

The planning input for M12's gen1 data (D44). `data/bin/g14_5d599f9`,
`horizon datagen --threads 14 --opening-plies 8 --per-game 0 --seed 7
--format packed`, default adjudication (1200 cp for 8 plies), in WSL on
the idle G14 ([script](raw/g7-datagen-probe.sh), [raw](raw/g7-datagen-probe.log)).
**Classic eval**, because `datagen` cannot run NNUE yet. G6 measured gen0
NNUE within 1% of Classic on NPS, but its games may differ in length.

| nodes/move | games | wall | games/s | positions (per game) | pos/s | M pos/h | W / D / B | adjudicated |
|---|---|---|---|---|---|---|---|---|
| 5,000 | 1400 | 34.5 s | 40.6 | 111,984 (80.0) | 3,249 | **11.7** | 687 / 313 / 400 | 714 |
| 20,000 | 700 | 52.7 s | 13.3 | 57,850 (82.6) | 1,099 | 4.0 | 350 / 154 / 196 | 346 |
| 50,000 | 280 | 53.3 s | 5.2 | 23,584 (84.2) | 442 | 1.6 | 138 / 76 / 66 | 121 |

At 5k nodes, 200M positions is about 17 h on this machine. Peak RSS was
286–293 MB for ~112k positions, because `datagen` holds every sample in
memory until the end: 88 B each, so 17.6 GB for 200M. G8 makes it stream.
The unscreened random 8-ply openings scored 60.2% for White at 5k nodes.

### gen0 self-play datagen (G8), 2026-10-23

`horizon datagen` after G8 (`1176c5d`, copied to `data/bin/g14_1176c5d`):
gen0 NNUE (`781b23c9`, AVX-512), the D44 settings: `--nodes 5000
--threads 14 --per-game 0 --format packed --opening-plies 8
--opening-plies-max 10 --opening-max-score 150`, streamed to one shard per
thread. In WSL on the idle G14 ([script](raw/g8-gen0-datagen.sh),
[raw](raw/g8-gen0-datagen.log)). Two runs: the 2-minute measurement, and
the launcher test (`data\gen1-datagen.ps1`: start, stop after 21 s, start
again, natural end; [raw](raw/g8-launcher-test.log)).

| run | games | wall | positions (per game) | pos/s | M pos/h | W / D / B | White scores | adjudicated | walks rejected |
|---|---|---|---|---|---|---|---|---|---|
| measurement, seed 1 | 3,091 | 124 s | 402,733 (130.3) | 3,245 at 120 s | **11.68** | 932 / 1305 / 854 | 51.3% | 486 | 1,471 (32%) |
| launcher, 2nd start | 2,564 | 98.2 s | 330,392 (128.9) | 3,364 | 12.13 | 743 / 1148 / 673 | 51.4% | 435 | 1,225 (32%) |

- **Throughput equals the G7 Classic probe** (11.7M/h), so 200M positions
  is still about 17 h. NNUE games are longer: 130 recorded positions per
  game against Classic's 80, 25 games/s against 40.6.
- **The screen works:** White's score went from 60.2% (unscreened 8-ply,
  Classic, G7) to 51.3%. It re-draws about one walk in three.
- **Memory:** peak RSS 279 MB for 400k positions. It no longer grows with
  the run (records go to disk as each game ends); not measured at 200M.
- **Duplicates** over the 402,733 records of the measurement: 1 exact
  (0.00%), 30,602 boards seen before (7.60%; occupancy + pieces + side to
  move). Over the launcher test's 402,023: 8.17%. The most repeated boards
  (30–32 copies) are late endgames, ply 150+, about ±3 pawns, mostly drawn,
  in 15 different shards: different games reaching the same position.
  About two thirds of duplicate pairs are near each other in one shard,
  that is, a position repeated inside one game short of threefold.
- **Stop** (SIGTERM through the launcher): games in progress finished, the
  report matched the records on disk (71,631), exit 0. The restart took a
  new seed and made only the remaining 328,369. A third start reported the
  target reached. The task's `wsl.exe` runs under Task Scheduler
  (`svchost`), not under the Claude session.

### gen1 self-play datagen run (G9 launch), 2026-10-23

The 200M-position run for gen1 (D44), launched with
`powershell -File data\gen1-datagen.ps1 start` at **2026-10-23 16:42:41**
(+03:00), seed 1792762961. Settings as G8 measured them, from
`data/gen1-datagen.sh`: `data/bin/g14_1176c5d`, gen0 (`781b23c9`, AVX-512),
`--nodes 5000 --threads 14 --positions 200000000 --per-game 0 --format
packed --opening-plies 8 --opening-plies-max 10 --opening-max-score 150
--sample-games data/gen1-games.jsonl --sample-every 500`, into `data/gen1/`
(14 shards), log `data/gen1-datagen.log`. Before the launch WSL had 7 of
8 GB free and nothing else running.

| at | games | positions | pos/s | M pos/h | W / D / B | adjudicated | walks rejected |
|---|---|---|---|---|---|---|---|
| 30 s | 769 | 98,699 | 3,284 | 11.82 | 222 / 339 / 208 | 125 | 376 |
| 570 s | 14,659 | 1,885,935 | 3,308 | **11.91** | 4,277 / 6,360 / 4,022 | 2,385 | 6,760 |

- RSS 279 MB at 10 minutes, the same as G8's 2-minute run.
- At 11.9M/h the run needs about 16.8 h, so it should end around 09:30 on
  2026-10-24. G10 records the full run (wall time, stops, the final report).
- The harness tests (25 cases, 42 s) and an 8-game smoke SPRT ran beside it
  in its first ten minutes. They made no visible difference to throughput.
- **Survived its session.** The launching session ended around 17:00, and
  the run kept going until it was **stopped by the user at 18:38:33**
  (2026-10-23): 6,952.2 s, 185,802 games (26.7/s), **23,996,881
  positions** (129.2 per game, 3,451.7/s = 12.43M/h overall), W 54,236 /
  D 80,985 / B 50,581 (White 51.0%), 30,383 adjudicated, 87,668 openings
  rejected, 378 games sampled. Exit 0, whole shards.
- **Resumed 2026-10-26 09:29:46** (seed 1792996186). **Stopped after
  315 s by an outside signal**: the log shows datagen's own "stop
  requested", whole games, exit 0, 990,156 positions (3,143.5/s). Nobody
  ran `stop`, and the Windows logs show nothing that explains it (a
  Defender definitions update and an Office reconfiguration that minute;
  no WSL update or service restart). The WSL distro had shut down
  afterwards. Cause not found.
- **The launcher now resumes by itself** ([copy](raw/g10-gen1-datagen.ps1)).
  `run` restarts the WSL side whenever it returns, unless `stop` left a
  flag file, the run lasted under 60 s, or it has restarted 50 times.
  Tested on a 2M target ([raw](raw/g10-launcher-restart-test.log)): a direct
  SIGTERM after 92 s → "restarting in 30 s" → a new seed with only the
  missing positions; then `stop` → no restart, task idle, no process.
- **Resumed again 2026-10-26 09:43:45** (seed 1792997025): 24,987,037
  present, 175,012,963 to go, about 14.7 h at 11.9M/h. Expected end
  around 00:30 on 2026-10-27.
- **Stopped 2026-10-26 18:34:09** with `gen1-datagen.ps1 stop` (flag file
  present, no restart): this stretch ran 31,824.3 s, 831,164 games
  (26.1/s), 107,270,444 positions (129.1 per game, 3,370.7/s), W 242,319 /
  D 362,153 / B 226,692 (White 50.9%), 135,681 adjudicated, 393,889
  openings rejected. Exit 0, **132,257,481 of 200,000,000 records** in
  `data/gen1/`. The same day,
  [`studies/gen1-datagen-games.md`](studies/gen1-datagen-games.md) found
  16.9% of those records are lone-king endings gen0 could not win, mostly
  labelled draws.
- **Resumed by the user 2026-10-27 09:05:45** (seed 1793081145):
  132,257,481 present, 67,742,519 to go. It ran 19,658.8 s, 524,313 games
  (26.7/s), 67,744,637 positions (129.2 per game, 3,446.0/s), W 152,602 /
  D 228,718 / B 142,993 (White 50.9%), 85,624 adjudicated, 247,408
  openings rejected. Exit 0 at **14:33:18 with 200,002,118 records**. The
  launcher restarted it once (it had not seen a stop flag), the new run
  found the target reached after 2 s, and the launcher stopped for good.
  That is the only automatic restart in the log.

**The whole run (G10):** 4 starts, 56 shards, 1 automatic restart (the
harmless one above), no outside stops after 2026-10-26's.

| | |
|---|---|
| datagen time (sum of the 4 stretches) | 58,750.3 s = **16.32 h** (elapsed 2026-10-23 16:42 → 2026-10-27 14:33, with stops) |
| games | 1,548,969 (26.4/s) |
| positions | **200,002,118**, 129.1 per game |
| throughput | 3,404 pos/s = **12.26M pos/h** (G7 estimated 11.7M/h, G9 measured 11.91M/h at 570 s) |
| results | W 451,390 / D 675,197 / B 422,382, White scores 50.9%, 43.6% drawn |
| adjudicated (resign) | 252,926 (16.3% of games) |
| opening walks rejected | 732,593 |
| games sampled | 3,131 |
| machine | G14, WSL `FedoraLinux-43`, 14 threads, `data/bin/g14_1176c5d`, gen0 `781b23c9` |

Log: [`raw/g10-gen1-datagen.log`](raw/g10-gen1-datagen.log).

### gen1 data fix and gen1 training run (G10), 2026-10-27

**Lone-king fix** (D48; `train/fix_lone_king.py data/gen1 data/gen1-fixed
--keep 0.1 --seed 0`): **74 s** on Windows for all 56 shards. Of
200,002,118 records, **29,650,845 (14.8%)** are a bare king against at least a
rook or a queen (16,765,376 labelled draw, 56.5%; 6,671,925 white win;
6,213,544 black win). Every one was relabelled a win for the stronger side,
2,963,414 kept (10%), **173,314,687 records written** (5.55 GB).
[Log](raw/g10-fix-lone-king.log). The count study's wider rule (two minors
count too) gives 33,840,224 (16.92%) at 200M
([log](raw/g10-bare-king-count-200m.log)).

gen0's scores on the 2.96M kept records, from the stronger side
([script](raw/g10-lone-king-scores.py), [log](raw/g10-lone-king-scores.log)):
median +570 cp, 10th percentile +305, 2.5% exactly 0 (draws found in search),
none negative. The training target at λ 0.7 now has median 0.864 (1 is a
certain win).

**Smoke** (2026-10-27 16:05, [log](raw/g10-smoke-train.log)): Lichess plus 3
fixed shards, 2 epochs × 200 batches on CUDA, 36 s: train 0.016067 →
0.010907, valid 0.010759 → 0.009484, 571k pos/s on the second epoch, exit 0.
λ per row ([log](raw/g10-lambda-check.log)): Lichess rows have no result (λ
forced to 1), every self-play row has one (λ 0.7).

**Launch:** `powershell -File data\gen1.ps1 start` at **2026-10-27
16:06:13** (+03:00), task `horizon-gen1`, log `data/gen1-train.log`
([launcher copy](raw/g10-gen1.ps1)). Config: `train.py --out nets\gen1
--epochs 200 --lam 0.7 --workers 3 --data data\lichess.bin` plus the 56
fixed shards in name order, defaults otherwise (batch 16,384, 6,104 batches
per epoch, lr 1e-3 → 1e-5 cosine, wd 0.01, holdout 1%, seed 0, as gen0's
`config.json`). **411,194,486 training records** in 57 files, drawn in
proportion to size: Lichess 58.3%, self-play 41.7%. A GPU log
(`nvidia-smi` every 5 s) runs beside it into `data/gen1-gpu.csv`.

The validation set (1,864,247 records: the first 2^17 of each file's 1% tail)
is mostly self-play, so its loss is **not comparable to gen0's** valid
column, which was Lichess only.

| epoch | train | valid | pos/s | beside it |
|---|---|---|---|---|
| 1 | 0.008830 | 0.009139 | 647,317 | the first duplicate count (thrashing, killed) |
| 2 | 0.007440 | 0.008681 | 671,900 | the same |
| 3 | 0.007122 | 0.008494 | 697,204 | duplicate count and promotion probes |
| 4 | 0.006963 | 0.008471 | 682,739 | — |
| 5 | 0.006841 | 0.008395 | 697,046 | footage recording begins |
| 6 | 0.006857 | 0.008376 | 629,853 | recording and rendering in WSL, the lone-king fix re-run |
| 7 | 0.006748 | 0.008324 | 647,807 | the same |
| 8 | 0.006726 | 0.008232 | 636,418 | the same (all clips done 16:28:20) |

Unloaded, the run makes ~690–697k pos/s, about 155 s an epoch; the
footage work beside it cost about 8%. GPU over the first 15 minutes: 93.6%
mean busy, 561 MiB, ~57–65 W (`gen1-gpu-live` clip). Expected end ~00:45 on
2026-10-28. G11 records the full run.

- **Stopped 18:49:58** after epoch 66, with `gen1.ps1 stop` (the log's
  "exit 1" is the trainer killed by `taskkill`). Windows then rebooted
  itself at 18:51 (Kernel-Power 577, system-initiated) to finish installing
  KB5127690, which had been staged since 2026-10-22; booted 18:51:35. This
  was while the user was installing OpenSSH. **Resumed 18:55:30** from
  `last.pt` at epoch 67, so only the epoch in progress was lost, plus
  5.5 min of downtime. 675–695k pos/s afterwards.
- The `nvidia-smi` logger died in the reboot: `data/gen1-gpu.csv` ends with
  two `[Unknown Error]` rows at 18:50. It was restarted at 19:29 into
  `data/gen1-gpu-2.csv`, so there's no GPU record for 18:50–19:29.
- Valid loss has been flat at 0.0079–0.0080 from about epoch 60 while the
  train loss keeps falling (epoch 78: train 0.006355, valid 0.007966, lr
  6.7e-4). It's still at high learning rate; the cosine decay is to come.

### gen1 training run, whole (G11), 2026-10-28

**Finished 2026-10-28 00:34:58**, `wrote nets\gen1\final.hnn`, exit 0, 200
epochs ([log](raw/g11-gen1-train.log); numbers from
[`raw/g11-summary.py`](raw/g11-summary.py), [output](raw/g11-summary.log)).
Wall time **8 h 28 min 45 s** from the 16:06:13 launch, of which 5 min
32 s stopped (the reboot above), so **8 h 23 min of training**. 200 × 6,104
× 16,384 = 20.0B positions seen. `nets/gen1/final.hnn` sha256
`2dcc80dc…a156`, short hash `cca22cca`.

| epoch | train | valid | lr | pos/s |
|---|---|---|---|---|
| 1 | 0.008830 | 0.009139 | 1.00e-03 | 647,317 |
| 10 | 0.006655 | 0.008191 | 9.94e-04 | 727,186 |
| 25 | 0.006448 | 0.008048 | 9.62e-04 | 692,639 |
| 50 | 0.006423 | 0.007911 | 8.55e-04 | 687,136 |
| 75 | 0.006426 | 0.007852 | 6.94e-04 | 674,492 |
| 100 | 0.006370 | 0.007832 | 5.05e-04 | 671,845 |
| 125 | 0.006368 | 0.007738 | 3.16e-04 | 673,824 |
| 150 | 0.006398 | 0.007645 | 1.55e-04 | 669,518 |
| 175 | 0.006376 | 0.007486 | 4.77e-05 | 679,496 |
| 200 | 0.006408 | 0.007444 | 1.00e-05 | 669,864 |

- Lowest valid 0.007442 at epoch 194. The train loss hardly moved after
  epoch 25 (0.0064–0.0065), while valid fell from 0.0080 to 0.0074, most of
  it after epoch 125 as the learning rate decayed (gen0 did the same).
  Valid is mostly self-play, so it's not comparable with gen0's (G10).
- **pos/s:** mean 681,778 over all epochs (median 677,104; min 629,853 at
  epoch 6, with footage work beside it; max 727,186). Mean 682,528 over
  epochs 9–200.
- **GPU** ([`raw/g11-gen1-gpu.csv.gz`](raw/g11-gen1-gpu.csv.gz) 16:07–18:50,
  [`raw/g11-gen1-gpu-2.csv.gz`](raw/g11-gen1-gpu-2.csv.gz) 19:29–00:34;
  every 5 s, 5,607 samples): busy 94.8% mean, 561–593 MiB, 55.8 W mean
  (max 90.8 W). Board energy over the 7.80 h with samples: **0.43 kWh**
  (GPU board only, from `power.draw`; the 39 min without a record are not
  in it). The logger was stopped at 00:34:59 by the night job.
- **Time-lapse** clip `gen1-train-timelapse` (2:30, `watch_train.py --replay
  150` on the real log), recorded at 01:01 by the night job.

### G11 night job: parity, matches, endings (G11), 2026-10-28

`data\night-g11.ps1` (task `horizon-g11-night`, started 2026-10-27
19:57:30) waited for training, wrote the gen1 parity fixture, and ran
`data/night-g11.sh` in WSL ([ps1](raw/g11-night-g11.ps1),
[sh](raw/g11-night-g11.sh), [stamps](raw/g11-night.log)). Each stage's
wall time, from the stamps:

| stage | from | to | wall | conditions |
|---|---|---|---|---|
| fixture (`dump_parity.py nets\gen1\last.pt`) | 00:34:59 | 00:35:04 | 5 s | Windows, 1000 positions |
| parity, rebuild + test ×3 builds | 00:35:16 | 00:35:55 | 39 s | Release, Debug, Sanitize |
| SPRT gen1 vs gen0 (row 52) | 00:35:57 | 00:39:00 | 3 min 3 s | 14 workers, 20k nodes, with a 240 s clip beside it |
| (the SPRT clip finishing) | 00:39:00 | 00:42:32 | 3 min 32 s | — |
| gen1 vs Classic (row 54) | 00:42:32 | 00:45:52 | 3 min 20 s (match 85 s) | 14 workers, 120 s clip beside it |
| 50 ms match (row 53) | 00:45:52 | 01:00:47 | 14 min 55 s | 7 workers, nothing beside it |
| lone-king playout, 223 starts, gen1 5k | 01:00:47 | 01:01:06 | 19 s | 1 thread |
| promotion probe, gen1 | 01:01:06 | 01:01:09 | 3 s | 1 thread |
| clips (probe, time-lapse) | 01:01:09 | 01:04:54 | 3 min 45 s | — |

Whole job, end of training to `night-g11.sh` exit: **29 min 56 s**.

- **Parity** ([log](raw/g11-parity.log), [dump](raw/g11-dump-parity.log),
  [build](raw/g11-build.log)): the fixture is 1000 positions from
  `lichess.bin`, net exported from `nets/gen1/last.pt` (epoch 200).
  **Scalar, AVX2 and AVX-512 exact against the integer reference** (0
  positions differ) on Release, Debug and Sanitize. Against fp32: **mean
  7.73 cp, max 28.2 cp** on every path (budget ≤ 15 / ≤ 60; gen0 had 10.36 /
  36.53). The fixture's `net.hnn` (sha256 `a0ec599a…`) differs from
  `final.hnn` only in its header: the last 788,557 bytes (the weights) are
  identical, checked 2026-10-28 by hashing both tails, as G5 found for gen0.
- **Lone-king endings** (D48; [log](raw/g11-playout-gen1-5k.log)): the same
  223 starts as G10, `raw/g10-datagen-playout.py` with
  `NET=nets/gen1/final.hnn`, 5,000 nodes. gen1 **won 163** (73.1%),
  draw-fifty 53, draw-material 6, stalemate 1. Same starts: gen0 at 5k won
  59, gen0 at 50k won 115, Classic at 5k won 209 (G10 logs). Of the 222
  starts the logs share, gen1 won 107 that gen0 did not, and failed to win
  3 that gen0 won. KR vs K is still the weakest: gen1 19 of 35 (gen0 1).
- **Promotion probe** ([log](raw/g11-promotion-probe-gen1.log); same 153
  underpromotions from gen0's samples as G10): gen1's static eval, queen
  minus rook, **median +133 cp**, the queen lower in 18 of 124 (gen0: −158,
  lower in 106). Knight: +504, the queen lower in 1 of 20 (gen0 9). Bishop:
  +293, the queen lower in 2 of 9 (gen0 8).
- **Underpromotions actually played** ([script](raw/g11-promotions.py),
  [log](raw/g11-promotions.log)): against Classic at 20k nodes, gen1
  underpromoted 11 of 537 promotions (2.0%); gen0 30 of 443 (6.8%) in G6's
  same match. Against each other at 50 ms, gen1 6 of 448 (1.3%), gen0 12 of
  241 (5.0%).
- **Clips:** six rows on 2026-10-28 in `docs/showcase/recordings.md`; the
  parity clip was empty and re-rendered (HISTORY G11).

### gen2 self-play datagen run (G12's run), 2026-10-28

Started by the night job once the SPRT accepted: `data\gen2-datagen.ps1`
(task `horizon-gen2-datagen`; [ps1](raw/g11-gen2-datagen.ps1),
[sh](raw/g11-gen2-datagen.sh)), **2026-10-28 01:04:56**, pid 352699, seed
1793138696. The G9 settings with the new net: `data/bin/g14_1176c5d
datagen --net nets/gen1/final.hnn` (`cca22cca`, AVX-512), `--nodes 5000
--threads 14 --positions 200000000 --per-game 0 --format packed
--opening-plies 8 --opening-plies-max 10 --opening-max-score 150
--sample-games data/gen2-games.jsonl --sample-every 500`, into `data/gen2/`
(14 shards), log `data/gen2-datagen.log`. Games are named gen1. A clip
(`gen2-htop-datagen`, htop and the log, 2:00) was taken ten minutes in.

| at | games | positions | M pos/h | W / D / B | adjudicated | walks rejected |
|---|---|---|---|---|---|---|
| 600 s | 18,497 | 1,900,632 | 11.40 | 6,214 / 6,447 / 5,836 | 5,721 | 12,048 |
| 7,200 s | 220,351 | 22,688,501 | 11.34 | 72,450 / 78,722 / 69,179 | 66,651 | 141,193 |
| 32,070 s (09:59) | 978,179 | 100,805,932 | **11.32** | 321,626 / 348,616 / 307,937 | 295,096 | 626,881 |

- At 09:59, halfway: at 11.32M/h the remaining 99.2M take about 8.8 h, so it
  should end around **18:45 on 2026-10-28** (an estimate). RSS 274 MiB; WSL
  had 7.1 GB available.
- Compared with gen0's run (gen1's data, timeline G9/G10), gen1 plays
  itself **more decisively**: 103 positions a game (129), 35.6% draws
  (43.6%), 30.2% of games resigned by adjudication (16.3%). More walks are
  rejected at ±150 cp: 39% of the walks tried (G8 measured 32% for gen0).
  White scores 50.7%.
- G12 records the finished run, the lone-king count in it, and decides how
  to train gen2.

**Paused and finished (G12).** Stopped by the user at 2026-10-28 18:24:03
(`gen2-datagen.ps1 stop`, exit 0) after 62,346.4 s: 1,861,547 games,
191,830,548 positions, 11.08M/h at the end. Resumed 2026-10-29 09:54:04
(seed 1793256844, 14 more shards, 8,169,452 to go). It reached the target at
10:39:06 after 2,701.7 s (79,164 games, 8,170,998 positions, 10.89M/h). The
task's restart guard then ran once more, found the target reached and
stopped (`run returned after 0 s; not restarting`), as designed.

| | |
|---|---|
| total | **200,001,546 records, 1,940,711 games, 65,048 s = 18.07 h of datagen, 11.07M/h** |
| results | W 638,406 / D 690,893 / B 611,412; adjudicated 585,993; walks rejected 1,240,480 |
| machine | G14, 14 WSL threads, AVX-512; the pause wasted nothing (shards are whole games) |

Dataset: `datasets.md`, "gen1 self-play, for NNUE gen2".
Log [`raw/g12-gen2-datagen.log`](raw/g12-gen2-datagen.log).

### gen2 data fix and gen2 training run (G12), 2026-10-29

- **Lone-king fix (D48 rule, D49):** `train/fix_lone_king.py data/gen2
  data/gen2-fixed --keep 0.1 --seed 0`, **72 s** (Windows Python): 8,383,235
  found (4.19%), 839,139 kept, 192,457,450 records written.
  [log](raw/g12-fix-lone-king.log)
- **Duplicates:** 42 s for `data/gen2`, 40 s for `data/gen2-fixed`
  (`raw/g10-duplicates.py`, in-place sort, beside the starting trainer).
- **Smoke:** λ check on 200k rows of three files
  ([log](raw/g12-lambda-check.log)): Lichess result unknown (λ 1), self-play
  results known (λ 0.7). 2 CUDA epochs × 20 batches × 1024: ok
  ([log](raw/g12-smoke-train.log)).
- **Training launched 2026-10-29 10:41:35** by `data\gen2.ps1 start`
  (task `horizon-gen2`, `conhost --headless`, priority 4): `train\train.py
  --out nets\gen2 --epochs 200 --lam 0.7 --workers 3 --data
  data\lichess.bin` plus the 28 `data\gen2-fixed` shards in name order.
  From scratch, the gen1 hyperparameters (batch 16,384, 6,104 batches an
  epoch, AdamW lr 1e-3 cosine to 1e-5, wd 0.01, holdout 1%). 430,145,837
  training records in 29 files, 2,044,724 held out. Mix: Lichess 55.7%,
  self-play 44.3%.
- **GPU logger:** `nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw
  --format=csv -l 5` through `cmd /c ... >> data\gen2-gpu.csv`, from
  10:43:29. (Its `-f FILE` option wrote nothing in 40 s, so the redirect
  is used; and PowerShell 5.1 splits an unquoted comma list into separate
  arguments.)

| epoch | train | valid | lr | pos/s |
|---|---|---|---|---|
| 1 | 0.010227 | 0.011343 | 1.00e-03 | 681,180 |
| 2 | 0.008528 | 0.010853 | 1.00e-03 | 655,840 |

At ~2.5 min an epoch, 200 epochs take ~8.5 h: it should end around
**19:15 on 2026-10-29** (an estimate). G13 records the rest.

### gen2 training run, whole (G13), 2026-10-30

**Finished 2026-10-29 18:34:23**, `wrote nets\gen2\final.hnn`, exit 0, 200
epochs, in one stretch with no stop ([log](raw/g13-gen2-train.log); numbers
from [`raw/g13-train-summary.py`](raw/g13-train-summary.py),
[output](raw/g13-train-summary.log)). Wall time **7 h 52 min 48 s** from
the 10:41:35 launch, 41 min sooner than G12's estimate. 20.0B positions
seen. `nets/gen2/final.hnn` sha256 `5491c68f…72cb`.

| epoch | train | valid | lr | pos/s |
|---|---|---|---|---|
| 1 | 0.010227 | 0.011343 | 1.00e-03 | 681,180 |
| 10 | 0.007598 | 0.010176 | 9.94e-04 | 760,657 |
| 25 | 0.007376 | 0.010016 | 9.62e-04 | 764,461 |
| 50 | 0.007336 | 0.009987 | 8.55e-04 | 761,366 |
| 75 | 0.007247 | 0.009706 | 6.94e-04 | 756,460 |
| 100 | 0.007280 | 0.009633 | 5.05e-04 | 759,257 |
| 125 | 0.007197 | 0.009499 | 3.16e-04 | 760,542 |
| 150 | 0.007343 | 0.009349 | 1.55e-04 | 694,218 |
| 175 | 0.007352 | 0.009233 | 4.77e-05 | 695,121 |
| 200 | 0.007336 | 0.009071 | 1.00e-05 | 713,992 |

- Lowest valid at the last epoch, 0.009071; valid was still falling when
  the schedule ended (gen1's bottomed out at 194). As for gen1, the train
  loss settled by epoch 25 and valid fell mostly as the learning rate
  decayed. Valid is ~44% gen1 self-play, so it's not comparable with gen1's
  number (a different validation set).
- **pos/s:** mean **726,504** (median 732,030; min 654,124 at epoch 14, with
  the clips being recorded; max 764,461), the fastest run yet (gen1 681,778,
  gen0 ~690k). The rate stepped down from ~760k to ~695k between epochs 125
  and 150; why was not recorded.
- **GPU** ([`raw/g13-gen2-gpu.csv.gz`](raw/g13-gen2-gpu.csv.gz), every 5 s,
  5,641 samples 10:43–18:34): busy **97.0%** mean (gen1 94.8%), 561 MiB,
  66.1 W mean (max 105.2 W). Board energy over the 7.85 h with samples:
  **0.52 kWh** (GPU board only, from `power.draw`). The logger outlived the
  run by 3 min and then stopped by itself (the last rows read `[Unknown
  Error]`); no process was left to stop.
- **Parity fixture** (Windows, `dump_parity.py nets\gen2\last.pt
  data\lichess.bin data\parity`, 2026-10-30 09:27, [log](raw/g13-dump-parity.log)):
  1000 positions; quantisation vs fp32 mean 11.03 cp, max 39.40 cp (gen1
  7.73 / 28.2). gen1's fixture moved to `data/parity-gen1/`.

### G13 gate job: parity, matches, endings (G13), 2026-10-30

`data/g13-gate.sh` in WSL ([copy](raw/g13-gate.sh), [stamps](raw/g13-gate.log)),
started 09:28:20 from this session (the user's go), modelled on G11's night
job. Each stage's wall time:

| stage | from | to | wall | conditions |
|---|---|---|---|---|
| time-lapse clip | 09:28:20 | 09:31:59 | 3 min 39 s | `watch_train.py --replay 150` |
| parity, rebuild + test ×3 builds | 09:31:59 | 09:32:07 | 8 s | Release, Debug, Sanitize (nothing to rebuild) |
| SPRT gen2 vs gen1 (row 56) | 09:32:09 | 09:38:15 | 6 min 6 s (last game at 4 min 6 s) | 14 workers, 20k nodes, 240 s clip and a watch window beside it |
| gen2 vs Classic (row 58) | 09:38:46 | 09:42:09 | 3 min 23 s (match 93 s) | 14 workers, 120 s clip beside it |
| 50 ms match (row 57) | 09:42:09 | 09:56:17 | 14 min 8 s | 7 workers, cast-only clip and a watch window beside it |
| lone-king playout, gen2 5k | 09:56:17 | 09:56:35 | 18 s | 1 thread |
| lone-king playout, gen1 and gen2 at 100k | 09:56:35 | 09:58:04 | 1 min 29 s | 2 threads, in parallel |
| slope + promotion probes | 09:58:04 | 09:58:07 | 3 s | 1 thread |
| clips (probe; movetime render) | 09:58:07 | 10:00:23 | 2 min 16 s | — |

Whole job: **32 min 3 s**. The 100k playouts took 1.5 min, not the ~7 min
guessed from 20× the 5k time: won games end quickly.

### Rating scout vs Stockfish 19 (G13, D50), 2026-10-30

`bash data/g13-anchor.sh scout nets/gen2/final.hnn`, started 10:00:39
([script](raw/g13-anchor.sh), [stamps](raw/g13-anchor.log)). The four Classic
levels took 13 min (2:57–3:33 each, 40 games, 7 at once). The NN half ran
Classic by mistake (ledger rows 67–69: option order); stopped at ~10:21,
the script fixed and given a pre-flight check, and the NN half re-run as
`scout-nn` from 10:22:48 to 10:36:18 (13 min 30 s). Useful scout compute
26 min 30 s; wasted on the invalid half 7 min. 0 time forfeits in 480
games; mean think time 220–330 ms a move at 10 s + 0.1 s.

### Rating anchor vs Stockfish 19 (G13, D50), 2026-10-30

`bash data/g13-anchor.sh anchor nets/gen2/final.hnn "2625 2925" "3006 3190"`,
**10:36:38 → 15:28:11, 4 h 51 min 33 s** for 600 games at 60 s + 0.6 s, 7
at once (D50 estimated ~3 h; the games averaged 53–87 moves a side by level at
1.25–1.59 s a move, about 2 games a minute). Per level: gen2 vs 3006 1 h 14 min,
vs 3190 1 h 20 min; Classic vs 2625 1 h 5 min, vs 2925 1 h 12 min. Nothing
else heavy beside it: writing, small Python passes over finished games
files, one replay-page build (~2 s), and watch windows. The two cast-only
clips were drawn afterwards (`render`, from 15:28).

### Classic vs NN comparison (G14, SPEC §10), 2026-10-30

`bash data/g14-compare.sh` in WSL ([copy](raw/g14-compare.sh),
[stamps](raw/g14-compare.log)), **16:14:04 → 17:43:35, 1 h 29 min 31 s**
for seven 1000-game matches (ledger rows 74–80). Before it, the NPS
measurement (`testing/nps.py`, 5 rounds, ~1 min, 16:12:52). Machine on AC,
WSL load 0.36 at the start.

| stage | wall | conditions |
|---|---|---|
| 50 ms/move (row 74) | 597 s | 7 workers; cast-only clip and a Windows watch window beside it |
| clock 10 s + 0.1 s (row 75) | 4,102 s (68 min) | 7 workers; a watch window; mean 252–255 ms a move |
| 5k nodes (row 76) | 41 s | 14 workers |
| 100k nodes (row 77) | 403 s | 14 workers; its clip failed to start (a `set -u` bug in the script, fixed in the copy) |
| depth 6 / 8 / 10 (rows 78–80) | 31 / 59 / 138 s | 14 workers |

Beside the fixed-node stages: the 50 ms clip's render (17:33–17:35). After:
the harness suite (`test_harness.py` 39/39 in 24.4 s), the replay page
(`studies/comparison-replays.html`, 7,000 games), the `g14-game-820`
replay clip. PROGRESS guessed ~2 h; the clock match was the bulk.

**Harness fixes measured on the way:** stopping a pool early (8 workers,
20k nodes, stop after one pair) took **62 s** before the fix and **4.3 s**
after (three runs, 4.2–4.3 s); [log](raw/g14-test-harness.log).

### Rating anchor set-up (G12 for G13, D50), 2026-10-29

- **Stockfish 19** (`sf_19`, released 2026-09-05):
  `stockfish-linux-x86-64-universal.tar.gz`, 81,388,977 bytes, sha256
  `9defc0d4e55d49c65a6d042f3e571a39fcea499ade6dbe741b53b8c65e03611f`, equal to
  the digest GitHub publishes for the asset. Extracted to `data/stockfish/`
  (not in git); `id name Stockfish 19`, `UCI_Elo` 1320–3190.
- **Harness:** `--tc` clock, `multipv 1` score fix, per-move `ms` in game
  logs, `testing/anchor_rating.py`, `record_run.sh --no-render`.
  `testing/test_harness.py`: **29 cases in 34.6 s** (4 new clock cases), run
  beside gen2 training.
- **Smoke:** Classic vs Stockfish UCI_Elo 2000 at 5 + 0.05, 4 games in
  28 s, 2 workers (ledger row 55): the clock, the referee and the score
  parsing work end to end. Not a strength measurement.

### Builds and tests

- `testing/test_harness.py`: 25 cases in 42 s from 2026-10-23 (G9: adjudication, run beside the 14-thread datagen).
- `ctest`: 120 C++ cases in ~16–18 s (Release); 121 from 2026-10-22 (G3); 125 from 2026-10-23 (G8, `datagen_test`), 10.3 s; 127 from 2026-10-31 (G16b, two clock tests), 12.2 s Release, 145 s Debug, 95 s Sanitize.
- `testing/test_stats.py --slow` (simulated SPRT error rates): ~4 min.

### The showcase tablebase and the grading (G16), 2026-10-31

All on the G14 in WSL, engine binary `data/bin/g14_1176c5d`; the engines were
not changed. Study: `studies/road-not-taken.md`.

| job | size | wall | notes |
|---|---|---|---|
| retrograde solve, K+R vs K and K+Q vs K | 399,112 + 368,452 legal positions | 3.1 s (1.48 + 1.57 s) | one core; [log](raw/g16-solve.log), table sha256 `b88c232f…`, `548ff329…` |
| forward proof of both tables | 767,564 positions | 1.1 s | 0 wrong |
| UCI KRK comparison | 28,056 rows | 0.04 s | 0 differ; file sha256 `497b61d2…c7a9`, downloaded 2026-10-31 |
| playouts: 4 engines × 5k, 100k nodes | 681 starts each | 10 min 34 s (15:05:32 → 15:16:06), 8 processes at once | 5k: 66–172 s; 100k: 245 s (Classic), 267 s (gen2), 343 s (gen1), 634 s (gen0); [script](raw/g16-playouts.sh) |
| Stockfish 19 referee | 408 positions, 5M nodes (the 8 hardest 50M) | 10 min 43 s, one core, beside the playouts | fixed nodes, so sharing the CPU changes nothing; [log](raw/g16-stockfish-referee.log) |
| `evalmap`, 3 nets and Classic | 319,676 positions and their moves | 1.5 s for Classic; the nets not recorded | [log](raw/g16-evalmap.log) |
| patched 50 ms match (row 81) | 1000 games | 592 s, 7 workers | no other job, load 2.13 at the start, but **on battery and in Modern Standby** (found in G16b, below); [script](raw/g16-matestop-match.sh) |
| five clips | 1:56 of footage | not recorded | after the match, the machine otherwise idle; [script](raw/g16-clips.sh) |

### The mate-stop fix (G16b, D55), 2026-10-31

All on the G14 in WSL, binary `data/bin/g16b_548f538` (bench 3977846, sha256
`3fd33e04…`, byte-identical to `g16_matestop`). A sampler logged load and clock
speed every 30 s through both matches ([log](raw/g16b-machine.log)): load about
7, 3992 MHz reported.

| job | size | wall | notes |
|---|---|---|---|
| gates: two mutations, ctest on Release, Debug, Sanitize, the new tests 20 times | 127 cases each | about 12 min | all green, 0 of 20 failed; both mutations caught ([log](raw/g16b-gates.log), [script](raw/g16b-gates.sh)) |
| probes, stock / patched / stock (rows 82–84) | 200 games each | 118, 126, 125 s, 7 workers | the binary isn't why row 81 was shallow; [log](raw/g16b-probe.log) |
| fixed engine, 50 ms (row 85) | 1000 games | 596 s, 7 workers | mains; [script](raw/g16b-rerun.sh) |
| fixed engine, 10 s + 0.1 s (row 86) | 1000 games | 4171 s (1 h 9 min), 7 workers | mains, 0 forfeits, through two Modern Standby periods with no loss of depth |
| clip `g16b-mate-that-was` | 0:18 | under 1 min | moves played by [script](raw/g16b-clip-after.py), recorded by [script](raw/g16b-clip.sh) |

### The clips encoded for the site (R6), 2026-11-04

On the G14, from Git Bash, with the Windows ffmpeg 9.0.2 (winget
`Gyan.FFmpeg`), by `site/scripts/encode-clips.sh`: every row of
`recordings.md` from its 2560×1440 master to 1920×1080 H.264 (libx264
`-preset slow -crf 24 -tune stillimage`, `+faststart`, no audio) plus the
last frame with anything on it as a still, 1920 and 960 px wide. Power
state not recorded.

| job | size | wall | notes |
|---|---|---|---|
| first pass | 35 clips (2 done in a test) | 471 s | stills taken from the very last frame: five g16 clips end on a cleared screen, so their stills were blank; [log](raw/site-r6-encode-first.log) |
| second pass, `--force` | stopped after 4 | not recorded | seeking straight to the last frame with content landed past the end of `gen1-train-live`; fixed by decoding the second up to it |
| final pass, `--force` | **37 clips, 55 min 31 s of footage, 84.41 MiB** (mp4s and stills) | **619 s** | every clip at CRF 24, none re-encoded for size; largest `g13-sprt-live` 12.85 MiB (the master was 30.6 MB), Cloudflare Pages' limit is 25 MiB; screenshots taken alongside; [log](raw/site-r6-encode.log) |

### The engine tidy (G23, D59), 2026-12-04

On the G14 (WSL `FedoraLinux-43`), on mains throughout ([power history](raw/g23-power-history.log)), binary
`data/bin/g23_3869e8e` (bench 3977846).

| job | size | wall | notes |
|---|---|---|---|
| timed match, fix vs `g16b_548f538` (row 87) | 300 games, 60 s + 0.6 s | 8398 s (2 h 20 min), 7 workers | 11:52 to 14:12, load 0.6 at the start; 0 forfeits; [script](raw/g23-timed.sh), [log](raw/g23-timed.log) |
| per-move time profiles | the 600 anchor games, the 300 above | seconds | [script](raw/g23-time-profile.py); [before](raw/g23-time-profile-anchor.log), [match](raw/g23-time-profile-match.log) |
| WAC and ERET, Classic and NN (rows 88–91) | 411 positions × 2 engines × 2 movetimes | 233 s (1 s set) + 1118 s (5 s set), 4 runs side by side | [script](raw/g23-epd.sh), [log](raw/g23-epd.log) |
| poisoned-pawn referee, Stockfish 19 | 2 positions, 7 searches of 10 s | about 70 s | [script](raw/g23-poisoned.sh), [log](raw/g23-poisoned-pawns.log) |
| clips: `g23-timed-live` rendered, `g23-timed-replay` recorded and rendered | 3:00 and 1:30 | render time not recorded | the live clip is only the waiting screen (`recordings.md`) |
