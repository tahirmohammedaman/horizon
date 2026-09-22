# Study: what each search heuristic is worth, and when

**Question.** M5 added five textbook pruning and reduction techniques at once
and gained +350 ± 33 Elo over M4 (800 games). Which of them earned it?

**Method.** One binary, every technique behind a `HORIZON_PARAM` switch
(D9), so "off" is a UCI option rather than a different build. 500 games per
technique, 20k nodes/move, balanced book, paired openings.

## At M5 (2026-09-19) — material-only evaluation

| technique | Elo when switched on |
|---|---|
| late move pruning | **+87 ± 28** |
| reverse futility | **+64 ± 27** |
| null-move pruning | **+40 ± 28** (SPRT at M6: +46.3 ± 16.9, 1276 games) |
| futility pruning | +13 ± 27 |
| late move reductions | −12 ± 27 |

Three of five clearly help; futility and LMR did not. The individual gains
sum to +192, against +350 for all of them together: disabling one heuristic
leaves the others to cover for it, so single-feature ablation understates
each one, and most of the value is in the interaction.

**The prediction.** At fixed nodes, with an evaluation that knows only
material, a reduction that trades depth for breadth has little to trade on,
and a futility margin keyed on a coarse static score prunes close to
randomly. So both were kept, with the prediction written down that **both
would turn positive once there was a real evaluation (after M7)**.

## After M7 + the M9 Texel fit (2026-09-21) — the prediction checked

Same method, on a `HORIZON_TUNE` build of `bb6ba15`:

| technique | M5 | 500-game match | SPRT [0, 5] |
|---|---|---|---|
| late move reductions | −12 ± 27 | +30.7 ± 26.7 | **+35.3 ± 14.6**, ACCEPTED, 1630 games |
| futility pruning | +13 ± 27 | +14.6 ± 25.8 | **+9.3 ± 6.7**, ACCEPTED, 7142 games |

Both confirmed. LMR moved by ~47 Elo — the largest single swing in the
project from a change that touched no search code at all: a better
evaluation made an existing reduction worth having. Futility's effect is
small and needed 7142 games to resolve, which is why 500-game matches never
settled it.

## A measurement that silently measured nothing

The first re-measurement used a plain Release binary. Tunables are only UCI
options in a `HORIZON_TUNE` build (D9), so `futility_max_depth=0` was
accepted and ignored. Both 500-game runs came back **exactly 50.0%** with
every pair in the LW/DD bucket: two fully deterministic, identical engines
mirroring each other on reversed colours. No error was raised. The lesson
kept: an exact 50% with the pentanomial concentrated in one bucket means
"the two sides are not different", not "no effect".

## Also measured along the way

- **Quiet checks at the first quiescence ply** (Tier 1, deferred since M4):
  SPRT ACCEPTED, **+9.8 ± 6.9**, 7252 games.
- **Node efficiency.** Depth-7 bench: M3 72,428,336 nodes → M4 11,602,123
  (6.2× fewer) → M5 198,246 (59× fewer). NPS fell at each step (13.4M → 8.0M
  → ~1.0M) because each node does more; the node count is what shows the
  trade was worth it.

Sources: [ledger](../ledger.md) rows 3–8, 10, 26, 34–38, 41.
