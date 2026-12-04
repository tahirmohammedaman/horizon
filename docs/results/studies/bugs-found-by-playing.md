# Study: the bugs no test found

Perft was exact on the full published suite from M2 onward. The unit tests
were thorough. And almost every bug that mattered was found by **playing
thousands of games** with a harness that checks invariants on everything it
sees: every move legal according to an independent referee process, exactly
one `bestmove` per `go`, and engine and referee agreeing on the position.

## Engine

| bug | rate / symptom | why tests missed it | what found it |
|---|---|---|---|
| **Castling that gives check along the back rank** was not flagged as check. The opponent was told it was not in check, generated ordinary moves, and the next ply captured the king; the engine crashed. | ~1 game in 700 | Needs the enemy king on the castling side's own back rank. Every published perft position has it on the far rank, where the rook can only check down a file — which was computed correctly. | a 1500-game run where the engine died |
| **Two threads writing to stdout without a lock.** Output was duplicated, not corrupted: `bestmove X` twice for one `go`, so the GUI's next `go` read the stale copy and the engine played two plies late forever. | ~1 game in 600, not reproducible run to run | Thread interleaving; `cin` tied to `cout` flushed from the main thread on every command read | the harness invariant "one `go`, one `bestmove`": the broken build violated it **703 times in 337 games**; the fixed build **0 times in 1400** |
| **Draw by repetition declared one move early** | deflated M4 vs M3 from +248 to +91 Elo (early draws) | — | playing games (M3–M5 session) |
| **King-safety cap reached in normal play** (D30) | −255 Elo | The code was "correct"; the design was wrong | an SPRT |
| **Off-by-one in the shelter table** — the commonest pawn arrangement scored 0 | part of the −255 | | a test asserting on the table |
| **`1ULL << 64`** in shelter code when the black king is on rank 8 (the starting position) | undefined behaviour | | the mirror-symmetry test, first run |
| **Search stopped deepening at the first mate found**, so it could not find a shorter one | a mate in 3 found at depth 5 not improved to mate in 2 until depth 11 | — | a mate test that began failing once the evaluation changed |
| **An iteration cut off by the clock was thrown away whole** (D59, G23), even when it had already proved a better move than the last depth's: 8.3 s of search ending in the move it had just refuted | 62–74% of late moves at 60 s + 0.6 s; **+33.7 ± 21.9 Elo** once fixed (row 87) | Bench and the depth-limited tests never abort an iteration, and every match before had the same rule on both sides; the symptom was "long thinks", which looked like the budget's own design | per-move think times rebuilt from the anchor games' files (`raw/g23-time-profile.py`), then one position replayed with its info lines |
| **A stale PV spliced in after a fail-high** at a PV node | printed PVs containing unplayable moves — indistinguishable from a TT bug | visible only in printed output | — |

## Harness and tooling

| bug | effect | what found it |
|---|---|---|
| **The tune build had no optimisation** — `CMAKE_BUILD_TYPE=tune` is not a type CMake knows, and it silently compiles with no flags (D27) | 188 knps vs Release's 2190; every M5 measurement took ~12× the wall time it needed | found while building M6 (D27) |
| Pool yielded results in completion order; results filed under the wrong opening | invisible in the score, fatal to replay | the harness's own tests |
| Pool discarded the crash reports it had collected when every worker died | lost the finding while reporting it | the harness's own tests |
| A "feature off" match against a non-tune binary, where the switch is a no-op | two 500-game runs measuring nothing | the signature: exactly 50.0%, every pair LW/DD |

## Backend / web (M8)

| bug | what found it |
|---|---|
| An illegal FEN from the client silently started the game from the initial position | a test whose own FEN was illegal |
| Rank coordinates drawn along the top edge | looking at the board in a browser |
| Eval bar signed by side to move rather than by the side that searched, so it flipped every move | looking at it |

## The pattern

1. Correctness past a certain point is found the way strength is: **play a
   lot of games and check invariants**, not by more unit tests.
2. **The instruments must be measured too.** The SPRT was validated by
   simulation (type I 4.3%, type II 4.0%, coverage 96.0% vs nominal 5/5/95)
   and every detector was proven by an engine broken on purpose
   (`testing/misbehaving_engine.py`). The one thing nobody measured — whether
   the tune build was optimised — cost more than any bug.
3. **A plausible number is not evidence.** A Texel fit whose error fell
   smoothly lost 199 Elo; a table value that looked like a sign error turned
   out to be right. Only games decided either.
