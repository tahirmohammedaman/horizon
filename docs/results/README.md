# Horizon — results

The measured record of the project: every Elo number, every tuning run, every
dataset, and what each one cost in wall-clock time. Written as it happened, so
that a later write-up (M15) can be built from facts rather than memory.

| file | what is in it |
|---|---|
| [`ledger.md`](ledger.md) | **every** match and SPRT, in order: what was compared, conditions, games, Elo ± CI, verdict, wall time |
| [`timeline.md`](timeline.md) | when each milestone landed, and the compute cost of every long-running job |
| [`datasets.md`](datasets.md) | every training/tuning dataset: how it was made, how big, what the filters dropped |
| [`studies/m5-search-ablation.md`](studies/m5-search-ablation.md) | per-feature search ablation, and the prediction it made that came true at M9 |
| [`studies/m7-classic-eval.md`](studies/m7-classic-eval.md) | building the handcrafted evaluation one SPRT at a time |
| [`studies/m9-tuning.md`](studies/m9-tuning.md) | Texel and SPSA: what worked, what did not, the Storm[1] investigation, closing the gate |
| [`studies/nnue-groundwork.md`](studies/nnue-groundwork.md) | M10/M11 engine and trainer groundwork: parity, speed, data pipeline |
| [`studies/gen0.md`](studies/gen0.md) | M11: the first trained net against Classic, +348 / +366 Elo; with a replay page of highlight games |
| [`studies/gen1-datagen-games.md`](studies/gen1-datagen-games.md) | why the gen1 self-play games look weak: 5k nodes, random openings, and gen0 failing won endgames (16.9% of gen1 is lone-king endings, mostly labelled draws) |
| [`studies/road-not-taken.md`](studies/road-not-taken.md) | the endgame tablebase kept out of the engines, built as a referee: how far gen0, gen1, gen2 and Classic are from perfect play, and the clock-only bug it found (G16) |
| [`studies/bugs-found-by-playing.md`](studies/bugs-found-by-playing.md) | the bugs no unit test found, and what found them |
| [`studies/time-management.md`](studies/time-management.md) | the 12–15 s thinks at 60 s + 0.6 s: an aborted iteration's proven move was thrown away; the fix, +33.7 Elo at the same clock use (G23) |
| [`studies/tactics-suites.md`](studies/tactics-suites.md) | WAC and ERET for both engines at 1 s and 5 s: level on tactics, the net 2.5× ahead on ERET, and the poisoned pawns (G23) |
| [`commit-map.md`](commit-map.md) | old commit hashes (as printed in `raw/` and in `data/bin/` names) to the published history (D41) |
| [`raw/`](raw/) | the original tool output behind the numbers, verbatim except that absolute paths were made repo-relative |

The stories and games that the public site will be built from (a learning
showcase, for chess fans and ML people alike) are kept beside this record
in [`../showcase/`](../showcase/README.md).

Design reasoning lives in the (internal) decision log and is referenced here
as `Dnn`; this directory holds what was *measured*.

---

## Method — how every number here was produced

Unless a row says otherwise:

- **Harness:** `testing/` (M6). Games are played in **pairs**: one opening,
  each engine taking each colour once. Legality of every move is checked by a
  referee engine process (`perft 1`), terminal state by the engine's `status`
  command — the harness contains no chess rules (D21).
- **Openings:** `testing/books/balanced8.book` — 3000 eight-ply lines screened
  by the engine for balance (D28). 39% of random eight-ply walks were already
  lost for one side, which is why the book is screened.
- **Time control:** **fixed nodes, 20,000 per move** — reproducible, and blind
  to speed. Where a change costs speed, an equal-time check is reported too
  (marked "equal time").
- **Scoring:** pentanomial over pairs (LL, LD, LW/DD, WD, WW), Elo with a 95%
  interval (D26).
- **SPRT:** generalised likelihood ratio, α = β = 0.05, LLR bounds ±2.94.
  "Gainer" bounds are [0, 5] Elo: accepting means "probably at least a few
  Elo better". Gate tests use threshold bounds (e.g. [100, 105] for "gains
  more than 100"). The implementation was validated by simulation before
  any real use: type I 4.3%, type II 4.0%, interval coverage 96.0%, against
  nominal 5% / 5% / 95% (1000 simulated tests per bound).
- **Integrity:** every run also counts illegal moves and crashes; every row in
  the ledger had **0 illegal moves and 0 crashes** unless it says otherwise.
  The harness's detectors were themselves tested against a deliberately
  broken engine (`testing/misbehaving_engine.py`).
- **Bench signature:** `horizon bench` at depth 13 over a fixed position set.
  The node count is the functional fingerprint of a build — a changed count
  is a functional change, an unchanged one is pure speed.

### Hardware

| machine | role | spec |
|---|---|---|
| Lenovo Yoga (the "Yoga") | everything through M9, all matches, datagen, Texel, SPSA, data extraction | Intel i7-1360P, 16 threads, 15 GB RAM, Fedora Silverblue; builds in a toolbox container (gcc 15.3.1 / clang 21.1.8); **no AVX-512** |
| ASUS ROG Zephyrus G14 | everything from M10 on: NNUE training, matches, the engine | Ryzen 9 7940HS (Zen 4, 8C/16T, **AVX-512** F/BW/VL/VNNI), 15 GB RAM, RTX 4060 Laptop 8 GB (driver 617.42, CUDA 13.4), Windows 11. Engine and harness in WSL2 Fedora 43 (capped at 14 threads / 8 GB; gcc 15.3.1 / clang 21.1.8 / clang-format 21.1.8 / cmake 3.31.11 / ninja 1.13.1, the same compilers as the Yoga's toolbox); training in native Windows Python |

Match concurrency is noted per row where known; most runs used 7–15 of the
16 threads. Wall times are for the whole run on that machine, often with
other jobs sharing the CPU — they are costs, not benchmarks.

---

## Adding to this record

Every new measurement goes in `ledger.md` the same day, with its wall time and
concurrency, and its raw output goes in `raw/`. Long-running jobs (datagen,
fits, training runs, extraction) go in `timeline.md` under compute costs. A
number that is not written down here did not happen, as far as the write-up is
concerned.
