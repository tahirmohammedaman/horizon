# Study: the rating anchor, both engines against Stockfish 19 (G13)

2026-10-30, G14. Every Elo number in this project until today was
relative: gen0 over Classic, gen1 over gen0, and so on. This study puts
both engines on a public scale for the first time, as D50 planned, so the
rest of the week can be chosen on real numbers.

## Method

- **The reference:** Stockfish 19 (`sf_19`, official
  `stockfish-linux-x86-64-universal`, sha256 `9defc0d4…611f`) with
  `UCI_LimitStrength` on and `UCI_Elo` set per level. Its source says the
  setting is anchored to the Stash engine and "covers CCRL Blitz Elo from
  1320 to 3190, approximately", and the calibration commit (a08b8d4e)
  puts that within **±100 Elo of CCRL**. That ±100 is a shared, systematic
  error on every number below. Statistics can't shrink it; only a
  different reference can.
- **Our engines:** binary `data/bin/g14_1176c5d` (bench 3,977,846).
  HorizonClassic (the M9 eval) and HorizonNN with `nets/gen2/final.hnn`,
  the gate's winner ([gen2 study](gen2.md)). This is the binary before the
  mate-stop fix (`548f538`, D55), and the anchor was not re-run on the fixed
  one: none of its 227 games with a mate claim was drawn, so that bug did not
  reach these numbers. Every game was on mains power
  ([history](../raw/g16b-power-history.log)).
- **Conditions:** 1 thread and 64 MB hash each, the engines' own time
  management on a clock, `balanced8` openings in colour-reversed pairs,
  our engine as referee for every move, adjudication on (resign: both
  engines agree on ≥ 1000 cp for 5 moves), 7 games at once on the G14's
  14 WSL threads (Ryzen 9 7940HS), nothing else heavy beside it.
- **Two stages:** a scout at 10 s + 0.1 s, 40 games at each of four levels
  per engine, to find where each engine sits; then the measurement at
  **60 s + 0.6 s**, 150 games at each of two levels per engine (the scout
  estimate ±150, capped at 3190). Rating per level from the score;
  combined by `testing/anchor_rating.py`.
- **Why the clock flatters Stockfish:** a limited Stockfish picks its move
  at a depth set by the level, so its strength depends little on time or
  hardware, while ours grows with both. A faster clock or slower machine
  under-rates Horizon.

## Results

| engine | level | games | score | Elo vs level | rating |
|---|---|---|---|---|---|
| gen2 | 3006 | 150 | +101 =26 −23, 76.0% | +200 ± 53 | 3206 ± 53 |
| gen2 | 3190 | 150 | +44 =64 −42, 50.7% | +5 ± 33 | 3195 ± 33 |
| Classic | 2625 | 150 | +107 =13 −30, 75.7% | +197 ± 61 | 2822 ± 61 |
| Classic | 2925 | 150 | +33 =26 −91, 30.7% | −142 ± 54 | 2783 ± 54 |

**HorizonNN (gen2): about 3198 CCRL Blitz** (±28 statistical, ±~100
calibration). **HorizonClassic: about 2800** (±41, ±~100). The two levels
of each engine agree within their intervals (3206 / 3195; 2822 / 2783),
which is what the method needs: the scale is locally consistent.

0 illegal moves, 0 crashes and **0 time forfeits** in 600 anchor games and
320 valid scout games; the clock (`run_match.py --tc`) and `timeman.cpp`
ran a match for the first time.

Against the project's targets (CLAUDE.md): HorizonNN 3000–3300 ✓;
HorizonClassic 2850–3050, about 50 short, inside the calibration error.

## The Classic–NN gap, two ways

| | gap |
|---|---|
| anchored separately, 60 s + 0.6 s | 3198 − 2800 = **398** |
| direct match, gen2 vs Classic, 20k nodes (row 58) | **+545 ± 50** |

The direct match makes the gap about 150 bigger. The conditions differ
(fixed nodes against a clock), so this is not a clean test, but the
direction matches the usual experience that engines sharing a search
exaggerate each other's differences: they make the same kind of mistakes,
and the better eval punishes exactly those. Against an unrelated opponent
the gap shrinks.

## Time scaling, scout against anchor

| engine | scout 10 s + 0.1 s | anchor 60 s + 0.6 s | change |
|---|---|---|---|
| Classic | about 2775 ± 68 | about 2800 ± 41 | +25 |
| gen2 | about 3156 ± 55 | about 3198 ± 28 | +42 |

Both engines rate higher with six times the time, as expected against an
opponent whose strength is mostly time-independent. The changes are
inside the scout's error bars, so they are a direction, not a measurement.

## Time use

Mean think time 1.25–1.59 s a move (Stockfish the same within 6%). By
phase, the same for both engines: about 2.95 s a move over plies 1–30,
1.40 s over 31–80, 0.63 s after. The longest single thinks were 12.5–15.0 s,
always early (moves 5–9): a fifth to a quarter of the 60 s base on one
early move. It didn't cost a game (0 forfeits), but it's a time-management
habit worth a look ([details](../raw/g13-anchor-details.log)).

## The first games

| match | first win | first loss |
|---|---|---|
| gen2 vs 3006 | game 9, White, mate in 50 moves | game 12, Black, resigned at move 111 |
| gen2 vs 3190 | game 7, White, resigned at move 50 | game 8, Black, resigned at move 31 |
| Classic vs 2625 | game 13, White, mate in 25 | game 5, White, resigned at move 77 |
| Classic vs 2925 | game 10, Black, resigned at move 58 | game 11, White, resigned at move 32 |

(In the order the games ended; adjudication resigns for the side both
engines agree is lost.) gen2's first win against 3190 started from a book
line where Black's king had already walked to f7 (`1.Nc3 f6 2.f4 Kf7`);
410 of `balanced8`'s 3000 lines walk a king inside the book
([count](../raw/g13-book-kingwalks.log)). Colour-reversed pairs cancel the
bias of such lines, not their oddness.

## What went wrong on the way

The first scout's NN half was HorizonClassic in disguise: the script sent
`EvalMode=NNUE` before `EvalFile`, the engine refused the mode without a
net loaded and stayed on Classic, and nothing in the match logs showed it.
It scored 7.5% against 3190 and 3100; the real gen2 on the same openings
46.2% and 56.2% (ledger rows 63–69, [probe](../raw/g13-option-order.log)).
The script now loads the file first and checks, before any game, that the
engine reports `eval NNUE net`. The anchor's games were all played after
that fix. Stories: "The impostor".

Also: limited Stockfish saved three of gen2's won games with a desperado
stalemate (stories, "The queen that wanted to die").

## Files

- Games and logs: `raw/g13-anchor-{nn-sf3006,nn-sf3190,classic-sf2625,classic-sf2925}-60_0.6.{log,jsonl.gz}`;
  scout `raw/g13-anchor-scout-*` (the invalid half as `…-invalid-*`).
- [`raw/g13-anchor-rating.txt`](../raw/g13-anchor-rating.txt),
  [`raw/g13-anchor-scout-rating.txt`](../raw/g13-anchor-scout-rating.txt),
  [`raw/g13-anchor-details.log`](../raw/g13-anchor-details.log)
  ([script](../raw/g13-anchor-details.py)),
  [`raw/g13-find-stories-anchor.md`](../raw/g13-find-stories-anchor.md).
- The script [`raw/g13-anchor.sh`](../raw/g13-anchor.sh) (fixed) and its
  stamps [`raw/g13-anchor.log`](../raw/g13-anchor.log).
- Replay page: [`rating-anchor-replays.html`](rating-anchor-replays.html).
