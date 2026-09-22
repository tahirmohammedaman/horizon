# Study: NNUE groundwork (M10/M11) — before the first real training run

Status at the handover to the training machine: everything that does not
need a GPU is built, tested and measured on the laptop. **What remains:**
the real gen0 training run (G14, RTX 4060) and running the parity test on
the AVX-512 path, which has never executed (the i7-1360P has no AVX-512).

This page will be extended with the gen0 training run: data, hyperparameters,
wall time, loss curve, parity on all three SIMD paths, and Elo against
Classic.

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
scalar and AVX2.

## Speed

On one middlegame position, both under the same background load:
**NNUE 373 knps vs Classic 615 knps — 1.65× slower**, against an M11 limit of
10×. (Classic has since gained ~7% in eval cost from the M9 terms; not
re-measured.)

Training-side decode (`format.features`): 0.074 s per 16k-position batch,
≈220k positions/s single-threaded under load — likely the GPU's bottleneck
on the G14, so DataLoader workers are the first thing to tune there.

## Expectation for M11

The first network is expected to be **weaker** than the tuned Classic (the
roadmap estimate was ~2650 vs ~2850 Elo). Classic cleared M9 at +112 over its
untuned baseline, so the gap at gen0 may be larger than estimated. The
network overtakes through self-play generations (M12), not at gen0.

Sources: internal decisions D3, D35, D36; M10/M11 section of the progress log.
