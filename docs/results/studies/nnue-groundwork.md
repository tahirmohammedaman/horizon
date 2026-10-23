# Study: NNUE groundwork (M10/M11) — before the first real training run

Status at the handover to the training machine: everything that does not
need a GPU is built, tested and measured on the laptop. On 2026-10-22 (G3)
the G14 ran the AVX-512 path for the first time, and it passes. It also
trained on CUDA, which found a corrupt-record bug in the data (below).
**What remains:** the real gen0 training run.

The gen0 training run (data, hyperparameters, wall time, loss curve, parity
on all three SIMD paths) is in the timeline, "gen0 training run", and its
Elo against Classic is in the [gen0 study](gen0.md).

## Architecture

- **Input:** 768 features (6 piece types × 2 colours × 64 squares), per
  perspective.
- **Network:** 768 → 512 ×2 (one accumulator per side) → 1, SCReLU.
- **Inference:** int16 weights; lazily updated incremental accumulator;
  scalar, AVX2 and AVX-512 kernels chosen at runtime. A second instantiation
  of the same search, `Search<NnueEval>` (D3) — the two engines differ only in
  evaluation.
- **Trainer:** PyTorch, AdamW with a cosine schedule; exports `.hnn`, loaded
  by the engine with strict header checks. PyTorch 2.14 (CPU) runs on Python
  3.14 on the laptop; the CUDA build is for the G14.

## Training record (D35)

32 bytes, little-endian, fixed size: 64-bit occupancy, one 4-bit piece code
per occupied square, score and result from White's side, side to move, ply,
fifty-move clock. Castling rights and en-passant are deliberately omitted
(the network does not read them, and dropping them is what lets 32 pieces
fit in 16 bytes).

Every filter that needs the rules of chess runs **in the engine**
(`horizon pack`), not in Python — see the Lichess extraction in
[datasets](../datasets.md), where 242.0M of 409.7M positions were kept and
every rejection is counted by reason.

## Parity: is the int16 engine computing the same function as the trainer?

On the first smoke-test net (20k self-play positions, 3 short CPU epochs),
int16 engine vs fp32 trainer: **mean 10.0 cp, max 43.8 cp** over 1000
positions — not the "within a few centipawns" the spec asked for.

That number alone could not distinguish "quantisation" from "subtle bug". An
independent numpy implementation of the *integer* pipeline matched the
engine **exactly, on all 1000 positions**, so the gap is quantisation — and
the arithmetic predicts it: rounding the output weights costs about
SCALE / QB / √12 · √(Σa⁴), roughly 10 cp when most hidden units are active.

So `nnue_parity_test` asks two questions (D36):

| check | tolerance | catches |
|---|---|---|
| engine vs integer reference | **exact** (zero) | arithmetic and SIMD mistakes |
| engine vs fp32 | mean 15 cp, max 60 cp | feature-layout and weight-order mistakes (these cost hundreds of cp) |
| SIMD paths vs each other | exact | kernel mistakes |

**Both detectors were verified by breaking the engine on purpose:** swapped
output halves fail 999 of 1000 exact checks and put fp32 error at 450 cp; a
wrong castling-rook square fails the incremental-accumulator test on the
first castle.

Smoke-net result: engine = integer reference on 1000/1000 positions on
scalar and AVX2 (Yoga).

### AVX-512, first run (G14, 2026-10-22)

Ryzen 9 7940HS under WSL2, which exposes AVX-512 F/BW/CD/DQ/VL/VNNI/IFMA/VBMI.
The tests loop over `supported_paths()` and skip any path the CPU lacks, so
the first thing to check is that the run lists AVX-512 at all. It does:
`SIMD paths on this machine: scalar avx2 avx512`.

Same smoke fixture (`data/parity/`, sha256 `fc32f41e…`), gcc 15.3.1 Release:

| path | vs integer reference | vs fp32, mean | vs fp32, max | incremental == refresh |
|---|---|---|---|---|
| scalar | 1000/1000 exact | 10.00 cp | 43.76 cp | 2076 positions, 28 castles, 2 e.p., 102 promotions |
| avx2 | 1000/1000 exact | 10.00 cp | 43.76 cp | same |
| **avx512** | **1000/1000 exact** | 10.00 cp | 43.76 cp | same |

All 6 `nnue*` cases (8,137 assertions) pass on Release, on Debug (whose
accumulator asserts it equals a refresh on every evaluation) and on the
ASan/UBSan build. Log: [`raw/g14-avx512-parity-smoke.log`](../raw/g14-avx512-parity-smoke.log).

### The first CUDA-trained net

A 60-step net (3 × 20 × 1024 on `lichess_head.bin`, RTX 4060), dumped with
`dump_parity.py` and checked by a separate build pointed at its fixture:

| path | vs integer reference | vs fp32, mean | vs fp32, max |
|---|---|---|---|
| scalar, avx2, avx512 | 1000/1000 exact | **16.18 cp** (budget 15) | 52.1 cp (budget 60) |

So the arithmetic is right on every path, but this net's quantisation cost
is over the mean budget. The two nets are not comparable: different data and
far fewer steps. Even so, it is a warning for the gen0 gate (G5). By D36's
estimate the cost grows with √(Σa⁴) over the active hidden units, and if
gen0 misses the budget D36 says the lever is QB and the output product
width, not the tolerance. Log: [`raw/g14-parity-cuda-smoke.log`](../raw/g14-parity-cuda-smoke.log).

## A data bug found by the first CUDA run

The second epoch crashed in `format.features` with `IndexError: index 16 is
out of bounds`. One record in `lichess_head.bin` had 35 pieces, and the full
`lichess.bin` has 11,639 such records, with 33 to 63 pieces each. They are
Lichess analysis-board positions. `Position::set` accepts them, the record
holds 32, and `horizon::pack` wrote the extra nibbles past `pieces` (and
past the struct from 40 pieces). Epoch 1 only missed it by luck of the
shuffle.

Fix: `horizon pack` rejects a position with more than `PACKED_MAX_PIECES`
and counts it, `pack()` asserts the precondition, and a test feeds a
33-piece and a 40-piece FEN through `horizon pack`. The test fails with the
check disabled and passes with it. The dataset was filtered rather than
re-extracted, which gives an identical result ([datasets](../datasets.md)).
Self-play data is unaffected, because a game never has more than 32 pieces.

## Speed

On one middlegame position, both under the same background load:
**NNUE 373 knps vs Classic 615 knps — 1.65× slower**, against an M11 limit of
10×. (Classic has since gained ~7% in eval cost from the M9 terms; not
re-measured.)

Training-side decode (`format.features`): 0.074 s per 16k-position batch,
≈220k positions/s single-threaded under load — likely the GPU's bottleneck
on the G14, so DataLoader workers are the first thing to tune there. The
G14's CUDA smoke run trained at 208k pos/s at batch 1024, which is in line
with that. G4 measures it at the real batch size.

## Expectation for M11

The first network is expected to be **weaker** than the tuned Classic (the
roadmap estimate was ~2650 vs ~2850 Elo). Classic cleared M9 at +112 over its
untuned baseline, so the gap at gen0 may be larger than estimated. The
network overtakes through self-play generations (M12), not at gen0.

Sources: internal decisions D3, D35, D36; M10/M11 section of the progress log; G14 phase G3.
