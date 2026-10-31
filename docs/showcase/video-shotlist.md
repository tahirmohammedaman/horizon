# Video shot list

For the planned video (D47: Sebastian Lague style, no presenter, generated
visuals and terminal footage, a voice-over). It follows the site's chapters
(`site-plan.md`), so the two tell the same story in the same order. Per
story: the footage that **exists** (a clip in `recordings.md`, drawn in the
house style), the **graphics** that would have to be made (animations; none
exist yet), and **re-runs** that could still be filmed for real (each one a
choice for the user, never a mock-up).

Footage legend: clip names are `recordings.md` rows; masters in
`C:\Users\tahir\Videos\horizon\<date>-<name>\`, sources in `recordings/`.

## Act 1: the experiment (site ch. 1)

| beat | footage | graphics to make |
|---|---|---|
| two engines, one search; only the judge differs | `g14-movetime-live` (cold open: gen2 vs Classic, 95.4%) | one search tree, two evaluation boxes plugged into it |
| what an Elo gap means | n/a | +541 as an expected score; the ratings on one line, with Stockfish's levels beside them |

## Act 2: the rules (ch. 2)

| story | footage | graphics to make | re-run possible |
|---|---|---|---|
| Magic numbers, found once | none | the multiply-shift-lookup, one rook square, blockers lighting up | n/a |
| Two characters that hid every header | none | a quick gag: the folder vanishing from `git status` | n/a |
| Counting to 3,195,901,860 | **`g15-perft-depths`** (11 s, depth 7 lands last: hold it) | the tree widening 20 → 400 → 8,902 …; the missing-pawn typo (213M against 194M) | n/a |
| The referee who doesn't know the rules | any live match clip, e.g. `g11-classic-live` | three processes, the referee asking `perft 1` and `status` | n/a |
| The castling move that forgot it gave check | none | the position (from `tests/movegen_test.cpp`): O-O, the rook checking along the rank through e1 | ☐ build the pre-fix commit and film the reference generator failing on it (a bug on screen, D47) |
| The engine that played two moves late | none | two threads interleaving `bestmove` | ☐ pre-fix build under the harness: the "one go, one bestmove" check firing (703 in 337 games then) |
| Drawn one move too early | none | the repetition count, off by one | n/a |

## Act 3: search (ch. 3)

| story | footage | graphics to make | re-run possible |
|---|---|---|---|
| Five tricks, worth more together than apart | none | nodes at depth 7: 72.4M → 11.6M → 198k, as a tree being pruned; the ablation bars (alone vs together) | ☐ `horizon bench` on M3/M4/M5 builds side by side, node counts racing |
| A prediction that came true | none | LMR −12 at M5, +35.3 at M9: the same switch, two evaluations | n/a |
| The mirror image that took three times as long | none | the two mirrored boards; depth counter 4 vs 11 | ☐ `go depth 11` on both positions, the mate score changing at depth 11 (cheap, real) |

## Act 4: measuring (ch. 4)

| story | footage | graphics to make |
|---|---|---|
| Stopping as soon as you know | **`g11-sprt-live`** (LLR crosses at ~42 s), **`g13-sprt-live`** | the LLR as a random walk between two bounds; pairs → pentanomial buckets |
| Exactly 50% | none | every pair a mirror image: LW/DD, LW/DD, LW/DD … |
| Random openings aren't fair | none | random walks, 39% already lost; the screen at ±1.5 pawns |
| Testing the testers / Throwing away the evidence | none | the broken-on-purpose engine caught by each detector |
| The logs that were wiped overnight | none | the scratch folder emptying; the ledger's "not recorded" cells |
| The draws that were really a win and a loss | none | the middle bucket split in half; 15 losses → 29 |

## Act 5: the handcrafted engine (ch. 5)

| story | footage | graphics to make | re-run possible |
|---|---|---|---|
| Knowing where pieces belong (+337) | none | a knight's table as a heat map | n/a |
| King safety made it 255 Elo worse | none | both kings' danger hitting the cap, a rook's swing from nothing | n/a |
| The tuner that believed a hundred positions | none | Adam's step for a rare weight: Storm[1] −20 → +191 | n/a |
| The number that looked like a bug and won | none | the pawn on our second rank, past the shield | n/a |
| The bitboard nobody read | none | the M9 gate: +38 → +78 → +112.6 | n/a |

## Act 6: the first net (ch. 6)

| story | footage | graphics to make |
|---|---|---|
| Thirty-five pieces on a chessboard | none | the 33–63-piece setups from the analysis board; nibbles spilling past the struct |
| A net that learned from Stockfish's homework | **`gen0-train-timelapse`** | 768 → 512×2 → 1; the distillation target |
| The GPU was waiting for the CPU | **`gen0-gpu-starved`**, then **`gen1-gpu-live`** | mean GPU busy 29.7% → 93.6% |
| Is the fast engine computing the same thing? | **`g11-parity`**, **`g13-parity`** (a blink: hold the last frame) | fp32 vs int16, the ~10 cp predicted on paper |
| It sees it coming six moves earlier | gen0 vs Classic games via `watch_match.py` on `raw/g6-*` (a replay, labelled) | eval graphs of the two engines on one game |

## Act 7: self-play (ch. 7)

| story | footage | graphics to make |
|---|---|---|
| 1.5 million games against itself | **`gen1-selfplay-viewer`**, **`gen1-htop-datagen`**, **`gen2-htop-datagen`** | games per hour, positions to 200M |
| A queen up, and it can't win | **`g10-game-83843`** | the lone king running; 56.5% of these endings labelled a draw |
| It would rather have a rook | **`g10-promotion-probe`** → **`g11-promotion-probe-held`** → **`g13-promotion-probe`** (three nets, the preference fading) | n/a |
| (the fix) | **`g10-fix-lone-king`** | relabel and thin, D48 |
| The child beats the parent | **`gen1-train-live`**, **`gen1-train-timelapse`**, **`g11-sprt-live`**, **`g11-classic-live`** | Elo by generation |
| The child plays itself | **`g12-game-442256`** (the rook left hanging for eight moves) | n/a |
| The grandchild barely beats the child | **`gen2-train-live`**, **`gen2-train-timelapse`**, **`g13-sprt-live`**, **`g13-movetime-live`** | +24.4 at nodes, +10.8 at time |
| Learning to push the king into the corner | none yet (G16 may add) | the static eval's missing slope: Classic 659 → 587, gen1 flat |
| The film that lasted a tenth of a second | `g11-parity` (as redrawn after the fix) | the 33 ms sliver |

## Act 8: Stockfish (ch. 8)

| story | footage | graphics to make |
|---|---|---|
| The impostor | **`g13-scout-nn-sf3190`** (7.5%) then **`g13-scout-gen2-sf3190`** (46.2%), same openings | the option order, EvalMode before EvalFile |
| 3200: the first real number | **`g13-anchor-nn-live`** | the fit through Stockfish's levels, ±28 and ±~100 |
| The queen that wanted to die | rating-anchor replay page | the desperado queen's moves |
| Knowing when to stop | none | Elo per hour of each remaining option (D51) |

## Act 9: the comparison (ch. 9)

| story | footage | graphics to make |
|---|---|---|
| Same speed, one move deeper, 541 points stronger | **`g14-movetime-live`** | equal time / nodes / depth bars; NPS 1.04×; one ply deeper |
| The opening that hands over the king | **`g14-game-820`** | the mate in seven, move by move |

## Act 10: the road not taken (ch. 10, G16)

| story | footage | graphics to make |
|---|---|---|
| The tablebase we didn't build | **`g16-retrograde-solve`** (paced for the camera, and it says so; the real solve is 3 s), then **`g16-flawless`** | 1994 vs now: 28,056 of 28,056; the same position, three endings side by side |
| Worse than a random move | **`g16-gen0-shuffle`**, **`g16-classic-hangs`** | the bars: random 10.8%, gen0 7.5%, gen2 23.4%; gen2's eval falling with true distance, 720 to 510 cp |
| The mate that wasn't | **`g16-mate-that-wasnt`**, then **`g16b-mate-that-was`** (same position, the fix) | "engine says 13, truth 8"; 12 of 1000 on a clock, 0 of 938 at fixed nodes; the one line of code; 12 → 0 and 8 → 0 |
| The afternoon the laptop was unplugged | no footage: a graphic | gen2's depth over row 81, the step at 15:20, beside row 85's flat line; "same program, same match, different afternoon" |

## Gaps, in one place

- **Chapters 2–5 have one clip between them** (`g15-perft-depths`). They
  happened before the recorder existed (D47 dates from 2026-10-26). Most
  of it is graphics work, and the ☐ re-runs above are the real footage
  still possible. Each is a short, cheap run; none changes the engines.
  The user picks which, if any (G17 or video production).
- **No clip of a whole gen0 vs Classic game**: `watch_match.py` on
  `raw/g6-nodes-games.jsonl.gz` game 599 (thirteen moves) would make one,
  as a labelled replay.
