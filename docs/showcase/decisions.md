# Decisions

Why Horizon is built the way it is. The project keeps a decision log as it
goes: each entry records a choice, the alternatives, the evidence and what
was rejected. These are the entries the stories, games and results on this
site cite, copied from that log and tidied for an outside reader: machine
paths and notes about how the work was scheduled came out, and the
reasoning stayed. Where an entry was later changed, it says so itself
("supersedes", "refines").

"The author" is the project's developer, who made every choice marked as
theirs; the recommendations put to them are recorded with each one (D49).
Dates are 2026. "Row N" is a row of the [results ledger](../results/ledger.md);
M0–M16 are the project's milestones and G1–G22 its working phases on the
second machine. "SPEC" is the internal design document; its section numbers are kept so
the entries stay checkable against it.

The entries are grouped by what they decide; within a group they keep
their numbers, which are the order they were made in.

---

## The engine's shape

How the program is put together: one search shared by two ways of judging a
position, the rules in one place, and how it is built.

### D3 — Evaluation as a template policy, not a virtual interface
**Date:** 2026-09-19 · **Status:** accepted

The naive design is `class Evaluator { virtual Value evaluate() = 0; }`. It's
wrong here, because NNUE evaluation is not a pure leaf function — it maintains an
accumulator that must be updated incrementally as the search makes and unmakes
moves. So the real interface includes `on_make_move` / `on_unmake_move` hooks.

With `virtual`, HorizonClassic pays an indirect call on *every node* for empty
hook bodies. As a template parameter those compile to zero instructions.
`Search<ClassicEval>` and `Search<NnueEval>` are instantiated once each, and
dispatch happens a single time at the UCI boundary.

Cost: longer compiles, bigger binary. Both irrelevant at this scale.

### D4 — One binary, `EvalMode` UCI option
**Date:** 2026-09-19 · **Status:** accepted

Two executables would duplicate the UCI layer and complicate test-harness
config. One `horizon` binary with `setoption name EvalMode value Classic|NNUE`.
It reports the active mode and net hash in `id name`, so match logs are never
ambiguous about what actually played.

### D5 — Neither the frontend nor the backend implements chess rules
**Date:** 2026-09-19 · **Status:** accepted

Not just a nod to the no-library constraint. Two independent rules
implementations silently drift apart, and "the board says this is legal but the
engine disagrees" is a miserable bug to chase. The engine is the single
authority for legal moves, game status, and SAN — and it's the one that's
perft-verified.

### D9 — All search tunables in `params.h` from day one
**Date:** 2026-09-19 · **Status:** accepted

Every magic constant in the search is declared through a macro that registers it
as a UCI option under `HORIZON_TUNE`. This is what makes SPSA tuning possible
without editing code per experiment, and SPSA is worth 50–150 Elo over the
project. Retrofitting this across a mature search is miserable, so it costs
nothing now and a lot later.

### D14 — Sliding-attack backend is compile-time; only NNUE SIMD dispatches at runtime
**Date:** 2026-09-19 · **Status:** accepted · **Refines D2**

D2 said "runtime dispatch via CPUID" for PEXT vs magics. Implementation changed
this: `attacks_bb()` is the hottest function in move generation, called several
times per node, and a runtime branch there costs more than the PEXT/magic
difference buys. It is now a configure-time choice (`HORIZON_PEXT=AUTO` probes
`/proc/cpuinfo`), with CI building both.

Runtime dispatch is still the right call for NNUE SIMD, which runs once per
evaluation rather than several times per node, and where the AVX-512 VNNI vs
AVX2 gap is large enough to be worth a predictable branch.

Consequence: deployment builds per target ISA, which Docker handles fine.

### D15 — Magic constants are embedded, not searched at startup
**Date:** 2026-09-19 · **Status:** accepted

The magic search is deterministic under a fixed seed but costs ~160 ms. The
SPRT harness spawns engines hundreds of thousands of times per test run, so
that is hours of pure startup across a campaign. Constants now live in
`magic_numbers.h` (regenerate with `scripts/gen_magics.sh`); init is a 6 ms
table fill.

The search is kept as a fallback if the embedded constants ever fail their
collision check, so changing the seed or mask construction degrades startup
speed rather than correctness. `tests/attacks_test.cpp` verifies the tables
exhaustively, so stale constants fail loudly.

### D18 — Terminal-state detection is a UCI command, not backend logic
**Date:** 2026-09-19 · **Status:** accepted · **Implements D5**

D5 says neither the frontend nor the backend implements chess rules. That is
easy to state and easy to violate accidentally, because "is this game over?"
feels like orchestration rather than rules — and then the backend grows a
`is_checkmate()` and there are two rules implementations again.

So the engine answers it directly. `status` reports side to move, legal move
count, whether the side to move is in check, and the terminal result
(`checkmate`, `stalemate`, `draw-fifty`, `draw-material`, `draw-repetition`,
or `none`). The backend, the frontend and the match runner all call it.

This paid for itself immediately: the M3 and M4 match harnesses are written
against `status` and `perft 1`, and neither knows a single rule of chess —
which is what makes "no illegal moves in N games" a claim the harness can
actually verify rather than assume.

### D23 — All engine output goes through one mutex, and cin is untied from cout
**Date:** 2026-09-19 · **Status:** accepted

The search thread prints `info` and `bestmove`; the main thread keeps reading
commands and must answer `isready` without waiting, because the protocol says
so. That is two threads on one stream. Worse, `std::cin` is tied to
`std::cout` by default, so *every* `getline` flushed cout from the main
thread — the race was on every command read, not only the ones that print.

The symptom is what makes this worth an entry. It does not corrupt a line; it
**duplicates** one. The engine emits `bestmove X` twice for a single `go`, the
GUI reads the second copy as the answer to its next `go`, and from then on it
is one move behind — playing every move two plies late. Hundreds of games
later a stale move finally happens to be illegal and the engine looks like it
has a movegen bug.

Rate: about one game in six hundred, and not reproducible. The same 1500-game
match run twice produced it once and not the second time.

Two rules follow:

1. **Any stream an engine thread writes to is guarded**, including in tests.
2. **A protocol invariant is a testable invariant.** One `go` produces exactly
   one `bestmove`. The harness now checks that after every move and fails
   loudly; with the check watching, the broken build violates it 703 times in
   337 games, and the fixed build 0 times in 1400. Before the check, the same
   bug surfaced as one unexplained illegal move per few hundred games.

The second point generalises past this bug. The harness had been treating the
engine as a black box that emits moves; treating the *conversation* as
something with invariants worth asserting is what turned an unreproducible
mystery into a five-minute diagnosis.

### D27 — An unrecognised CMake build type is an error, not an empty flag set
**Date:** 2026-09-19 · **Status:** accepted

`scripts/build.sh tune -DHORIZON_TUNE=ON` set `CMAKE_BUILD_TYPE=tune`. CMake
does not recognise it and does not warn — `CMAKE_CXX_FLAGS_TUNE` is simply
empty, so the build runs with **no optimization flags at all**.

The resulting binary is correct. It benches the same node count. Nothing in
its behaviour is wrong. It is 11.6× slower, and the only symptom is that
measurements take eleven times longer than expected — which is easy to blame
on the machine, and which nobody questions because a tuning build being
"a bit slower" sounds plausible.

Every per-feature measurement in M5 ran on it. At fixed nodes the Elo numbers
survive, because both sides were the same binary; the cost was throughput,
against the one resource D8 identifies as the project's bottleneck.

Now a `FATAL_ERROR` listing the valid types, and `HORIZON_BUILD_DIR` for the
case that actually wanted a separate directory rather than a new build type:

```bash
HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON
```

The general lesson, which is the same one as D22: a configuration mistake that
produces *working* output is worse than one that fails, because nothing ever
points at it. Anything the build trusts without checking gets a check.

---

## How a change is judged

The referee: how two versions of an engine play each other, how the result
is scored, and which number counts as the headline.

### D12 — Headline benchmark is equal wall-clock
**Date:** 2026-09-19 · **Status:** accepted

Three metrics, three different questions:
- **Equal depth** flatters NNUE (3–10× slower per node). It's a legitimate
  *eval-quality* diagnostic, reported as a labelled ablation, never as the
  headline.
- **Equal nodes** is reproducible where wall-clock on a throttling laptop isn't.
  Used for CI and per-patch A/Bs.
- **Equal wall-clock** is the only metric that answers "which engine is
  stronger," correctly charges NNUE for its cost, and is comparable to the
  public Elo scale because it's what every real testing framework uses.

NPS ratio is always reported alongside Elo.

### D21 — The match runner is the seed of the M6 harness, and it implements no rules
**Date:** 2026-09-19 · **Status:** accepted

`match.py` began as a way to check the M4 gate and turned into the most
valuable tool in the project so far. It plays paired openings between two UCI
engines, reports the score and Elo with a 95% confidence interval, and —
crucially — verifies every move against a referee engine process before
playing it.

It knows no chess rules. Legal moves come from `perft 1`, terminal state from
`status` (D18), and the openings themselves are random walks generated by the
referee. That is what turns "no illegal moves in N games" from an assumption
into a measurement, and it is what caught the castling bug: the engine died
mid-match, and the harness printed the exact game.

It belongs in `testing/` and is most of what M6's worker needs. Moving it
there is the first task of M6 rather than a rewrite.

Corollary learned the hard way: **never rebuild a binary while a match is
running against it.** The running processes are killed and it looks exactly
like an engine crash. Copy binaries somewhere stable first.

### D26 — Pentanomial scoring over pairs, and the SPRT verified by simulation
**Date:** 2026-09-19 · **Status:** accepted

Two decisions that only make sense together.

**Pairs, not games.** Openings are already played twice with colours reversed,
so the pair is the natural unit of observation. Its variance is materially
smaller than twice a game's, because the two halves share an opening and that
correlation is precisely what pairing buys. Scoring the halves as independent
games throws it away.

This also sharpens the self-play check. A deterministic engine against itself
scores exactly one point per pair, so **every** pair must land in the middle
category. That is an invariant, not a statistic — where the old trinomial
version could only say the score was near 50%, which a colour bug costing 30
Elo would also produce. The 1400-game self-play run recorded under D23 was
reporting −0 ± 16 Elo for a quantity whose interval is properly undefined.

**Simulated, not inspected.** The generalised likelihood ratio fits the
distribution over the five categories by maximum likelihood under each
hypothesis, and an implementation that gets this subtly wrong still produces
plausible numbers that move in the right direction. The only way to find out
whether the bounds mean what they claim is to run many tests against a known
truth and count the mistakes. Over 1000 simulated tests each:

| | measured | nominal |
|---|---|---|
| type I (accepting a null-true patch) | 4.3% | 5% |
| type II (rejecting a patch truly at elo1) | 4.0% | 5% |
| Elo interval missing the truth | 4.0% | 5% |

All three conservative, which is what Wald's inequality predicts and what a
correct implementation should show. These live in `test_stats.py --slow`.

### D28 — Opening books are screened by the engine, and tracked in the repo
**Date:** 2026-09-19 · **Status:** accepted

Random legal walks are unbiased between two engines, which is why they were
good enough for M4 and M5. They are also wasteful: **39% of random eight-ply
walks are already lost for one side** by a shallow search's reckoning, and a
game decided by a random blunder before either engine has made a decision of
its own is variance with no signal in it.

Lines are now kept only if a shallow search calls the position roughly level
(|score| ≤ 50 cp by default). With a material-only evaluation that screen is
almost exactly "nobody has hung a piece yet"; once the evaluation understands
position it will also drop structurally lost lines, and the threshold is the
knob.

The book generator asks the referee engine for legal moves and for the score,
so D21 still holds — the harness implements no chess.

**The book file is tracked.** A result is reproducible only if the positions
it was measured on are, and 120 KB is nothing next to being able to re-run an
M7 measurement in M13 and get the same answer.

### D34 — SPSA and Texel propose; the SPRT decides
**Date:** 2026-09-20 · **Status:** accepted

Neither tuner writes into the source. Texel prints its tables and
`scripts/apply_weights.py` pastes them in; SPSA prints the UCI options it
arrived at and the `run_sprt.py` command to test them with.

The reason is not ceremony. Both optimise a proxy — Texel a logistic fit to
game results over a fixed position set, SPSA a noisy score over a fixed
opening book — and both can overfit the thing they were given. A tuner that
commits its own output makes the proxy the definition of better, and the one
measurement in this project that is allowed to do that is a game (D8).

The −199 Elo fit above is the argument in one number: it improved its
objective monotonically for three hundred epochs.

---

## The handcrafted judge

HorizonClassic's evaluation: how its terms were added, tested and tuned.

### D29 — The evaluation is tapered from the first term, and tables are Texel's while scalars are SPSA's
**Date:** 2026-09-20 · **Status:** accepted

Two decisions about the shape of HorizonClassic, both made before any term
existed because both are expensive to retrofit.

**Tapered from the start.** Every term carries a middlegame and an endgame
value, interpolated by a phase counted from the pieces on the board. The king
is the clearest case — behind three pawns it is excellent while queens are on
and it is losing the endgame — but almost every term has a weaker version of
the same disagreement. Adding tapering later means revisiting every term and
every test that asserts on one.

The two halves are separate ints rather than packed into a single 32-bit word.
Packing is the traditional trick; it saves an add per term and costs a
sign-correcting shift that is easy to get subtly wrong. Measured: no
difference in nodes per second, because the compiler keeps both halves in
registers either way.

**Two tuners, two kinds of constant.** Scalar weights — bishop pair, isolated
pawn, king danger divisor — live in `params.h` behind `HORIZON_PARAM`, so
SPSA can walk them (D9). Tables — piece-square, mobility curves, passed pawn
and shelter by rank — live in the evaluation's own headers and are Texel's
job in M9. A parameter sweep walking a 64-entry table one value at a time
would spend the whole project on it; a least-squares fit against a million
positions does all of them at once and is the right instrument for a shape.

The dividing line is therefore not "important vs unimportant" but "few and
independent vs many and correlated".

### D30 — A term that is usually clipped is not a term
**Date:** 2026-09-20 · **Status:** accepted

King safety went in at −255 ± 40 Elo. Not mistuned: broken, and broken in a
way worth writing down because it looks like conservatism.

The danger score is quadratic in the attack weight, with a cap so that a
position with every piece aimed at one king cannot return something absurd.
The cap was 600 centipawns and the divisor 24, which meant an ordinary
middlegame produced danger *above* the cap for **both** kings. Two values
that should have largely cancelled were each clipped to 600, and what came
out was a swing of a rook manufactured out of nothing.

The general shape of the mistake: a cap is a backstop against the impossible,
not a working part of a term. Once it is reached in normal play it stops
being a limit and becomes a constant, and a constant applied to both sides
asymmetrically is worse than no term at all. The check is not "is the cap
large enough to be safe" but "how often is it reached" — and if the answer is
ever "routinely", the scale below it is wrong.

Rescaled (divisor 160, cap 500, shelter and storm halved) the same term
measures **+49 ± 21**. The difference between those two numbers is entirely
scale.

### D31 — Evaluation tests assert on tables, not on positions
**Date:** 2026-09-20 · **Status:** accepted

An evaluation is nearly untestable by assertion. A term worth 12 when it
should be worth 30 produces an engine that plays slightly worse, and no test
will ever say so — that is what the SPRT harness is for (D8). What *is*
testable is the structure, and the structure is where the bugs that cost
whole games live.

The rule learned three times in one milestone: **do not test a term by
comparing two positions.** Every attempt did the same thing.

- A test comparing a king on g1 against a king in the centre passed on the
  piece-square tables alone and failed the moment mobility existed — because
  the two positions it compared also differed in where the rooks stood.
- A shelter test compared 1010 against 1014 and called the difference a
  measurement of shelter; the pawns it moved to create the difference changed
  their own structure and piece-square values by an order of magnitude more.

Moving any piece to isolate a term changes what every other piece can reach.
So tests assert on the tables and curves directly — the tests target now
includes the evaluation's private headers for exactly this — and whole-eval
tests are reserved for claims that survive every term agreeing at once, like
mirror symmetry.

**Mirror symmetry is the one whole-position test worth having.** Of the ways
to get a piece-square table, a colour-relative term or a rank-indexed table
wrong, nearly all of them break it. It caught an undefined `1ULL << 64` in
the king shelter code on its first run — a shift reachable from the starting
position, which is to say from every game.

It is also mirrored on the FEN string rather than with the engine's own
square flipping, so the test cannot agree with the evaluation about which way
up the board is while both are wrong. And there is a test that the mirror
helper mirrors, because without it the symmetry test would pass just as
happily if the helper returned its argument.

### D33 — A weight is fitted only where there is evidence for it
**Date:** 2026-09-20 · **Status:** accepted

The first Texel fit reduced its error by 9% over 300 epochs and lost
**199 ± 38 Elo**. This is D30 again in a different costume, and it is worth
writing down in both.

The optimiser is Adam, chosen because the weights differ in scale by orders
of magnitude — a passed pawn on the seventh is 200 and a knight's mobility
step is 6 — and one learning rate cannot serve both under plain gradient
descent. Adam solves that by normalising each parameter's step by its own
gradient magnitude.

That normalisation is also exactly what throws away the one thing a sparse
feature's gradient was telling us. A weight that fires in a hundred
positions out of a million has a tiny gradient *because the evidence for it
is tiny*; Adam divides that out and gives it the same size step as a weight
fitted from every position in the set. After three hundred epochs it has
been driven wherever those hundred positions happened to point.

What came out looked entirely plausible as a column of numbers:

| weight | hand-authored | fitted | fires in |
|---|---|---|---|
| `Storm[1]` — enemy pawn on our second rank | −20 | **+191** | rarely |
| `Shelter[6]` — our pawn six ranks up | −13 | **+166** | rarely |
| `Connected[6]` | 50 | **+295** | rarely |

An enemy pawn on our own second rank scoring +191 *for us* is not a
mistuning, it is a sign error with a plausible magnitude, and the error
curve fell smoothly the whole way there.

So the tuner now counts how many positions each weight was actually seen in,
holds anything below `--min-support` at its hand-authored value, and scales
every other step by the square root of its support — by the precision of
the estimate rather than by nothing at all. The support distribution is
printed, because "fitted from 900 positions" is a fact about a number that
belongs next to it.

The general rule, and it is D30's: **a number that cannot be measured should
not be moved.** D30 was about a term whose cap was reached so often it had
become a constant; this is about a term measured from so few positions that
the fit is reading noise. Both look like reasonable numbers afterwards.

### D37 — Texel fits are applied at half strength, not regularised toward the prior
**Date:** 2026-09-21 · **Status:** accepted

After D33, the fit stopped chasing sparse weights and its held-out error
tracked training error with no sign of overfitting. Applied in full it
still measured −22 ± 25. Applied halfway (`apply_weights.py --shrink 0.5`)
it measured **+60 ± 33**, and in a later 800-game rerun **+49 ± 22**. The
fit points the right way and goes too far.

The principled version of "go less far" is an L2 pull toward the
hand-authored values (`--prior`): at its fixed point a well-supported weight
still moves a long way and a poorly supported one stays put. It measured
worse than the crude shrink — +26.5 ± 21 and +29.2 ± 21 at the two
strengths that kept 70% and 60% of the full fit's error reduction.

That says the overshoot is in the *well-supported* weights, which is the
opposite of a variance problem: the objective itself is biased relative to
playing strength, and more evidence for a weight makes it more confidently
wrong. So a uniform shrink is kept, and the next test is whether a fit on
four times the data (`data/quiet-gen2.epd`, 3.2M positions from 200k games,
generated 2026-09-21) still overshoots. If it does, the bias is
in the proxy, and the shrink is not a stopgap but the calibration.

**Resolved.** Refit on `quiet-gen2.epd` (3.2M positions, 4.4x `gen1`), fresh
baseline built from HEAD (`ce48607`), 800-game matches at each shrink level:

| shrink | Elo vs baseline |
|---|---|
| 1.0 (full) | −26.5 ± 21.7 |
| 0.75 | +28.7 ± 20.6 |
| 0.5 (half) | **+42.8 ± 21.3** |

More data did not move either end: full strength still loses by about the
same margin as the `gen1` fit (−22 → −26.5), and half still wins by about
the same margin (+49.0 → +42.8). A variance problem shrinks with data; this
did not. The bias is in the proxy — Texel's logistic fit optimises predicted
game outcome from a position, not the search's actual playing strength when
it trusts that table, and evidently overweights exactly the terms it is most
confident about. The shrink is the calibration, not a stopgap, until a
better proxy is found. `data/tuned-gen3.h` at `--shrink 0.5` is the fit
carried forward to SPRT and, if accepted, into the headers.

### D38 — A fitted table can look wrong and still be worth playing; the game says which
**Date:** 2026-09-21 · **Status:** accepted

The `gen3` fit (D37) SPRT-accepted at **+38.0 ± 15.1 Elo over 1552 games**
against the fresh `ce48607` baseline. Applying it broke three of 119 tests:
mobility-curve monotonicity (`KnightMobility`, `BishopMobility`,
`RookMobility`, `QueenMobility` all have non-monotone stretches, and
`QueenMobility[0].mg` is now slightly positive rather than negative), and a
sign flip in `Storm[1]` — "enemy pawn already on our own second rank" — which
the hand-authored table scores −20 and this fit scores **+192** before
shrink, +86 after. That value cascades into `terms::Storm[1].mg < 0` and the
whole-position king-safety sanity check both failing.

**This is not a new bug. It is D33's bug, and it survived the fix.**
`Storm[1]` fitted to +191 on `quiet-gen1.epd`; on `quiet-gen2.epd` — 4.4x the
data, a different 200k games — it fitted to +192. Support-weighting (D33)
scales *how fast* a sparse weight is allowed to move; it does not bound
*how far* it ends up after 400 epochs of a gradient that consistently points
the same way. Identical values from independent data rule out variance —
whatever is pulling `Storm[1]` positive is structural (most likely
collinearity: a pawn already on the defender's second rank is rare enough,
and correlated enough with the rest of the position, that the logistic fit
can explain outcomes by leaning on it without that being the causally
correct sign).

**Decided anyway to ship it**, on D34's own logic: neither tuner's output is
trusted because it looks right, only because a game says so, and a game
already said so, with this exact table baked into the binary that was
measured. Second-guessing an SPRT result because one term's sign offends
intuition is exactly the eyeballing D34 exists to rule out — the difference
from D33 is that D33's implausible table was never itself put through an
SPRT before being judged; this one was, and it won.

**What changed as a result:**
- `Storm[1]`, `Storm[2]`, `Shelter[6]`, and the mobility-curve shape checks in
  `eval_test.cpp` are downgraded from `CHECK` to `WARN` — still visible in
  test output, no longer a build gate. They were written to protect the
  hand-authored v1 table's design intent (D29–D31); once Texel is fitting the
  table from game outcomes, that intent is no longer the thing being
  measured, and blocking a measurably-stronger fit on it would be D34's
  mistake in reverse.
- The corresponding whole-position check (`a king in the middlegame belongs
  behind its pawns`) is downgraded the same way, for the same reason — it is
  downstream of `Storm[1]`.
- **Not changed:** `Shelter[r].eg == 0` / `Storm[r].eg == 0` stay hard
  `CHECK`s. Those are a structural fact about how the tables are built
  (middlegame-only terms), not a claim about what the fitted numbers should
  say, and the fit already respects them.

**What this does not settle.** `Storm[1]` specifically is worth a real
fix — not because it broke a test, but because it recurred identically
across two datasets, which is a stronger and more specific signal than "the
fit looks odd." Candidates, in rough order of effort: raise `--min-support`
until this weight is held (D33's mechanism, just not far enough); check
whether `Storm` and `KingAttackWeight` are collinear enough that one is
absorbing the other's signal; or accept it and let a future generation's
data settle it. None attempted yet — cheap while CPU is otherwise idle after
the M9 gate.

### D39 — Storm[1] was the prior's mistake, not the fit's; and M9 closes on new terms, not more tuning
**Date:** 2026-09-21 · **Status:** accepted · **Supersedes:** D38's reading of `Storm[1]` (its ship decision stands)

**Storm.** D38 shipped `Storm[1] = +86` (fitted +192, half strength) as a
suspected structural artefact, probably collinearity. Tested directly
instead: HEAD against the same binary with `Storm[1]`, `Storm[2]` and
`Shelter[6]` put back to their hand-authored values — **the fitted values
win, +8.1 ± 6.0 Elo, 8726 games, SPRT [0, 5] accepted.**

The reason is in how the term is indexed. `nearest_rank` takes the enemy
pawn nearest the king *in front of it*, so `Storm[1]` fires only when an
enemy pawn has already reached our second rank next to our king. That pawn
has gone past our shelter pawns: it cannot lever a file open, it is
normally blockaded by the king itself, and it is a target. The v1 table
called it the worst case of a storm; it is barely a storm at all.
Stockfish's tuned `UnblockedStorm[d][1]` carries the same sign (a bonus to
the defender). Two independent fits agreeing to within one centipawn was
never a warning sign — it was the data being consistent.

Also found: the king-safety whole-position test D38 downgraded "downstream
of Storm[1]" had no black pawn on the board. It used two queens and nothing
else — phase 8 of 24, mostly endgame, where a centralised king is correct —
and began failing when the king tables were fitted. With rooks and knights
added it holds by 170+ cp on every build and is a `CHECK` again. The Storm
shape `WARN`s now state the measured shape (ranks 3–4 negative, rank 2
above them) and none fire.

**Lesson, amending D33/D38:** when a fitted value looks wrong, check what
the feature *actually measures* before reaching for a statistical
explanation. "Enemy pawn on our second rank" read like "maximally advanced
storm"; what the code measures is "storm pawn that has already passed the
shelter", and the fit was answering that question correctly.

**M9 gate.** Texel + SPSA alone topped out at +37 (D37/D38, SPSA
rejected). Rather than revise the gate down, the owed eval work was done
and each piece SPRT'd on its own:

| change | Elo | games |
|---|---|---|
| gen3 Texel fit, half strength (`e345f56`) | +38.0 ± 15.1 | 1552 |
| threats: pawn/minor/rook on bigger pieces, hanging (`960761c`) | +53.4 ± 18.0 | 1148 |
| passed pawns: king proximity, free stop square (`4e02c9e`) | +41.7 ± 15.8 | 1322 |

Gate SPRT against `ce48607`, bounds [100, 105], 20k nodes: **ACCEPTED,
+112.6 ± 8.1 Elo, 5810 games**, 0 illegal, 0 crashes.
The new terms cost ~7% NPS (bench ~3.45M vs ~3.77M idle), so equal time
was checked too: **+94.3 ± 24.9 Elo, 600 games at 50 ms/move** — the gain
survives the clock.

This changes what M9 *is* — "tuning" became "tuning plus two missing
terms" — and that is deliberate: the gate's question is "is Classic a fair
baseline for NNUE", and a Classic with no threat or dynamic passed-pawn
knowledge was not one however well its tables were fitted. The tuner found
the ceiling of the features it was given; the Elo past that ceiling was in
features, which is what the +37 was saying.

**Not done, noted:** Texel refit with the new terms present (the tables
were fitted without them and may now double-count slightly), and SPSA over
the twelve new scalars. Both cheap, both optional; D34 applies to either.

---

## The net and its data

HorizonNN: where its training positions came from, how they are stored and
cleaned, and how the net is checked against its trainer.

### D11 — Self-play data generation, not pure Lichess distillation
**Date:** 2026-09-19 · **Status:** accepted

Distilling the Lichess eval database asymptotically approaches the labeling
Stockfish and in practice lands well short of it — call it a 2800 ceiling.
Everything above that comes from generating our own data with our own engine and
training on the **blend of search score and eventual game result**:

```
y = λ·sigmoid(score/400) + (1−λ)·game_result
```

Game results carry information the search score does not. Lichess data is the
bootstrap for gen0 only.

### D35 — The training record is 32 packed bytes, and the rules-based filters run in the engine
**Date:** 2026-09-21 · **Status:** accepted

The network trains from `horizon/packed.h`'s record: 64-bit occupancy, one
4-bit `Piece` per occupied square in square order, score and result from
White's side, side to move, ply, fifty-move clock. Fixed size,
little-endian, no version inside the record.

**What is left out, deliberately:** castling rights and the en-passant
square. The network does not read them, and dropping them is what makes 32
pieces fit in 16 bytes. A record therefore unpacks to a position that
*evaluates* the same and may not have the same legal moves; `unpack_fen` is
for evaluation and inspection only.

**The nibble is the engine's own `Piece` value**, colour in bit 3. Decoding
is a mask on both sides, never a lookup table that could be transposed on
one of them.

**Filtering Lichess data is a rules question**, so it is the engine's (D5).
SPEC 8.2 drops positions in check and positions whose best move is a
capture or promotion. `train/extract_lichess.py` only decompresses and
parses JSON; it pipes `<fen> ; <cp> ; <move>` into `horizon pack`, which
decides. Every rejection is counted by reason, because a filter that
silently drops 44% of the input is a finding — and one of those reasons
turned out to be Chess960 positions in the database, which the engine
correctly refuses and which were at first being counted as "malformed".

### D36 — NNUE parity is checked twice: exactly against an integer reference, and within a budget against fp32
**Date:** 2026-09-21 · **Status:** accepted · **Refines** SPEC 8.3

SPEC 8.3 says the int16 engine must match the fp32 trainer "within a few
centipawns". On the first smoke-test net it did not: mean 10 cp, max 44 cp.

That number alone cannot say whether the engine is wrong. A numpy rendering
of the integer pipeline (`export.integer_eval`) reproduced the engine's
result on all 1000 positions *to the centipawn*, so the gap is quantisation,
not a bug — and the arithmetic says why: rounding the output weights to
1/QB costs about SCALE / QB / sqrt(12) * sqrt(sum a^4), roughly 10 cp when
most hidden units are active.

So the fixture carries both numbers per position and the test asks two
questions:

- **Exact, zero tolerance:** the engine equals the integer reference on
  every SIMD path. Integer arithmetic has nothing to round differently, so
  any difference at all is a bug. This is what catches arithmetic and
  SIMD mistakes.
- **Budget:** the engine is within a mean of 15 cp and a max of 60 cp of
  fp32. This is what catches feature-layout and weight-order mistakes,
  which cost hundreds of centipawns, and it reports what quantisation costs.

Both detectors were checked by breaking the engine on purpose: swapped
output halves fail 999 of 1000 exact checks and put fp32 error at 450 cp;
a wrong castling rook square fails the incremental test on the first
castle. If a real net's quantisation cost turns out to matter in games, the
lever is QB and the output layer's product width, not the tolerance.

The SIMD paths are compared with each other for equality, not tolerance, for
the same reason — every kernel reproduces the vector instructions'
wrap-around in scalar code.

### D44 — gen1: 200M positions of gen0 self-play at 5k nodes, trained from scratch together with the Lichess set
**Date:** 2026-10-23 · **Status:** accepted (user choices, G7)

M12's first generation, decided after a measured datagen probe
(`docs/results/raw/g7-datagen-probe.log`; Classic eval as a stand-in for
NNUE, since G6 measured the two within 1% on NPS). On 14 threads it gave
11.7M positions/h at 5k nodes, 4.0M/h at 20k and 1.6M/h at 50k, keeping
every quiet position (about 80 per game).

- **Data:** gen0 NNUE self-play, **5,000 nodes/move, 200M positions**
  (about 17 h). This is the SPEC 8.2 bootstrap setting. The game result is
  the new signal here, and volume matters more than label depth, because
  even at 50k nodes a gen0 label is weaker than the Stockfish label behind
  the Lichess set. Every quiet position is kept (`--per-game 0`): the
  per-game cap of 12 was for Texel's ~900 parameters, and a net with 400k
  weights trained on 200M rows is not short of samples.
- **Openings:** a random walk of 8–10 plies, rejected if a search of the
  position it reaches (the datagen net, at the datagen node count) scores
  it outside ±150 cp (SPEC 8.2). The probe's unscreened 8-ply
  walks scored 60% for White (W 687, D 313, B 400 at 5k nodes), so the
  screen is needed. The 3000-line `balanced8` book is too small: fixed-node
  search is deterministic, and repeated openings would give repeated games.
- **Training:** gen1 is trained **from scratch** for 200 epochs on
  `lichess.bin` (242M records, result unknown, so λ is forced to 1 there)
  **plus** the self-play shards, with **λ = 0.7** on the self-play rows
  (SPEC 8.2's early value; lower it in later generations). Fine-tuning gen0
  on self-play alone risks forgetting the knowledge distilled from
  Stockfish. Pure self-play from scratch (D11 taken literally) is likely to
  start weaker than gen0. Either can be an ablation later.
- **Gate:** gen1 must SPRT-pass gen0 (M12). gen0 stays the reference net
  until then.
- **Match adjudication** (opt-in, flag recorded in every ledger row that
  uses it): resign once both engines have reported |score| ≥ 1000 cp for 5
  of their own moves in a row; draw once both have reported |score| ≤ 10 cp
  for 8 moves each, after move 40. In G6, 32 of 1000 games went to the
  400-ply cap.
- **Watching** (the author's standing request): datagen writes a sample of
  its games in the `run_match.py --games` format, so `watch_match.py` can
  follow them, and the trainer's log gets a live loss view. Neither may cost
  measurable throughput.

### D45 — Packed datagen streams to one shard per thread; the new opening screen is opt-in
**Date:** 2026-10-23 · **Status:** accepted (G8)

`horizon datagen --format packed --out DIR` now writes `DIR/t<NN>-s<seed>.bin`,
one file per thread, and appends each game's records as the game ends. A
17-hour run therefore holds nothing in memory (the old buffer would have been
17.6 GB for 200M positions) and a stop or a crash loses only the games in
progress. SIGINT/SIGTERM/SIGHUP finish those games, then exit.

- **One shard per thread, not one shared file**: no lock on the hot path, and
  a thread's records stay in game order, which the trainer's chunked shuffle
  assumes (`train/dataset.py`). Concatenating one run's shards in thread order
  gives exactly the single file the old code wrote.
- **An existing shard is refused**, so a restart must take a new seed. Two
  runs in one file could not be told apart, and the same seed would replay
  the same games. `data/gen1-datagen.sh` uses the time as the seed and asks
  for only the positions still missing.
- **The opening screen (`--opening-plies-max`, `--opening-max-score`) is off
  by default.** The defaults reproduce the Classic output byte for byte for a
  given seed, which keeps Texel's data reproducible (`scripts/tune.sh`). The
  gen1 launcher passes D44's 8–10 plies and ±150 cp. The screening search is
  left in the transposition table, because it searched the game's first
  position.
- EPD output (Texel) is still buffered and written as one file at the end.
  It is small.
- `--sample-games` lines use `run_match.py --games`'s schema plus `number`
  and a header with `"source": "datagen"`. `watch_match.py` scores those
  files as White against Black, since both sides are the same net.

### D48 — gen1's lone-king endings are relabelled as wins and thinned to a tenth

2026-10-27 (G10), the author's choice. gen0 cannot convert a bare king against
a rook or a queen (`docs/results/studies/gen1-datagen-games.md`), so its
self-play ran those endings to the fifty-move rule. In the finished 200M
records **29,650,845 (14.8%)** are such endings and 56.5% of them carry a
draw label. Trained as they stand, gen1 would learn that a forced win is a
draw, and one record in seven would be a trivial ending.

`train/fix_lone_king.py data/gen1 data/gen1-fixed --keep 0.1 --seed 0`,
per shard: where one side has only its king and the other has at least one
rook or queen, set the result to a win for the stronger side, and keep a
random tenth of those records (2,963,414; Lichess has 1,236). Everything
else is copied byte for byte. `data/gen1/` stays as datagen wrote it.

- **Why the rule needs a rook or a queen:** K+N+N against K is a draw, so
  "a rook's worth of material", as the count study used, would relabel
  real draws.
- **Why the relabel is safe:** datagen only writes positions whose best move
  is not a capture, so a bare king that could take a hanging rook is
  already gone. Stalemate traps are not checked.
- **What it does not fix:** the score is still gen0's, median +570 cp and
  flat (no pull toward the edge). With λ 0.7 the score is most of the target.
  So gen1 learns "winning" here, but it may still not learn *how* to win.

Rejected: keep all relabelled (too much weight on trivial endings), drop
them all (gen1 would know these endings no better than gen0), and rescore
them with a Classic search (gives the slope, but needs a new tool and a
few hours; it is the next step if gen1 still fails to convert). Tablebases
would need probing code, and a library for it would break the no-chess-
libraries rule.

### D49 — gen2: gen1's recipe with gen1's self-play; how decisions are weighed from here
**Date:** 2026-10-29 · **Status:** accepted (user choices, G12)

**gen2 is trained exactly as gen1 was, with only the self-play data
changed:** `data/lichess.bin` plus gen1's 200M self-play positions
(`data/gen2/`), the lone-king records relabelled and thinned with D48's
rule (`data/gen2-fixed/`), **from scratch**, 200 epochs, **λ 0.7** on the
self-play rows. gen0's games (`data/gen1-fixed/`) are not added. With one
change, the gen2 vs gen1 SPRT measures the new data alone.

What the choice rested on (the analysis the author asked for):

- **Lone king.** gen1 converts 163 of the 223 endings (gen0 59), but its
  static eval has no slope: K+R vs K scores 398 / 404 / 373 / 403 cp with
  the lone king moving from the corner to the centre, K+Q vs K 587–617, while
  Classic falls 659 → 587 and 1096 → 1038 (8 positions, a probe:
  `docs/results/raw/g12-lone-king-slope.log`). So D48 teaches "this is
  won" and not how to win it. The Elo at stake is close to nil (matches
  are adjudicated long before these endings, and 956 of gen1's 1000 games
  against Classic ended in mate); what's at stake is datagen compute,
  label quality, and how the engine looks to a watcher. So the main line
  does not wait on it. **Next step, decided by a measurement:** replay the
  223 positions with gen1 at play-level budgets. If it converts them, the
  problem lives only in datagen, and a datagen rule that ends these games
  as wins fixes it. If it doesn't, write **our own 3-piece endgame solver**
  (K+R vs K, K+Q vs K, retrograde from every mate, with the engine's own
  move generator, so not a library): exact distance to mate for the labels,
  datagen games ended early, perfect play in these endings for both
  engines, and a check against the known longest mates (10 and 16 moves).
  Rescoring with Classic now ranks last: the slope is ~70 cp at +600 (about
  0.03 in the target after the sigmoid), and putting Classic's judgement in
  the net's data blurs the M15 comparison.
- **Training.** Stockfish's retrains warm-start from the previous net with
  λ falling from 1.0 to 0.7–0.75 (official-stockfish/Stockfish PRs #4314,
  #4465), so 0.7 is in line with practice; no controlled comparison of
  warm start against from scratch was found. From scratch costs ~8.5 h of
  otherwise idle overnight GPU, keeps the result attributable, and is the
  only option once the architecture grows (v1→v3), where a warm start is
  impossible. A λ 0.5 sibling and a shorter schedule (gen1's train loss was
  flat after epoch 25; valid fell as the learning rate decayed) are
  ablations for idle GPU time, such as during gen3's datagen.

**How decisions are weighed from here (the author's rule):** (1) final
strength is not traded away; (2) Elo per hour: say how much Elo is at
stake, and prefer what runs unattended or on idle hardware; (3) stay true
to the project: no chess libraries, a clean Classic vs NN comparison,
measured not guessed, and a story worth telling (D46, D47); (4) one change
per generation on the main line, ablations beside it. Every decision put to
the author comes with pros, cons, a recommendation and the evidence.

**Ahead:** the net is still the smallest SPEC 8.1 shape (768→512×2→1,
`HIDDEN` a compile-time constant, one output). M12's gate asks for v1→v3,
and that is probably where most of the remaining Elo is; the v1 engine
work (1024 hidden, 8 output buckets, SIMD, parity) is CPU and code work that
can run while a generation trains.

---

## Where to stop

Measuring both engines on a public scale, and what that measurement decided:
when to stop training, what to leave out, and a last bug.

### D50 — Anchor both engines to a public scale now (G13), against Stockfish 19 at fixed UCI_Elo; it decides the rest of the scope
**Date:** 2026-10-29 · **Status:** accepted (user's choice, G12); run 2026-10-30 (G13): gen2 about 3198, Classic about 2800 (ledger 70–73); led to D51

**Why now, not at M15.** Every Elo figure so far is relative (Classic over
material +457, gen0 over Classic +348, gen1 over gen0 +106), and the
roadmap's absolute numbers (Classic ~2850, M11 ~2650) are guesses that have
never been checked; the M11 guess was off by ~550. The author wants to finish
in about a week, and whether the v1 net (SPEC 8.1) is worth its ~4–5 days
depends on where the engines stand. So the anchor moves from M15 (SPEC 10,
"external references") to G13, **right after gen2's gate**, on whichever
net wins. It is repeated once at the end on the final nets (~1.5–3 h) for
the published numbers. Not earlier: gen2 was still training, a gen1 rating
would be stale within hours, and timed games beside the trainer would
compete for CPU.

**Both engines**, separately: HorizonClassic and HorizonNN each get a rating
on Stockfish's scale. The difference of the two is a cross-check against
our own head-to-head (+497 ± 43 for gen1, row 54).

**The reference:** Stockfish 19 (`sf_19`, the official
`stockfish-linux-x86-64-universal.tar.gz`, sha256 `9defc0d4…611f`, equal to
GitHub's digest), in `data/stockfish/` (not in git), `UCI_LimitStrength`
true, `UCI_Elo` 1320–3190. Its source (`src/search.h`) says the setting is
"anchored to the Stash engine… Skill 0..19 covers CCRL Blitz Elo from 1320
to 3190, approximately", and the calibration commit (a08b8d4e, PR #4341)
says the Stash ratings are good only "to within ±100 Elo of CCRL". **That
±100 is a shared systematic error on every number the anchor produces**;
the statistical interval sits on top of it. Results are written "about X
on CCRL Blitz". A limited Stockfish chooses its move at depth `1 + level`
from four lines (MultiPV 4), so its strength depends little on time or
hardware, while Horizon's grows with both. A faster time control or a
slower machine therefore under-rates Horizon, not Stockfish.

**Settings:**

| | scout | anchor (the measurement) |
|---|---|---|
| purpose | find each engine's level | the rating |
| clock | 10 s + 0.1 s a game | **60 s + 0.6 s a game** |
| Stockfish levels | Classic 2200 / 2500 / 2800 / 3100; NN 2500 / 2800 / 3100 / 3190 | two per engine: the scout's estimate −150 and +150, capped at 3190 |
| games | 40 per level (20 pairs) | 150 per level (75 pairs) |
| wall time (estimate) | ~15 min | ~3 h |

Both stages: 1 thread and 64 MB hash per engine, 7 games at once (as the
50 ms headline matches, D12), `balanced8` openings in colour-reversed pairs,
our engine as referee for every move, adjudication on (resign at 1000 cp
for 5 moves, both engines agreeing; flagged in the ledger), every game
recorded with each move's time. Nothing else heavy runs beside it.

- **Why a clock, not fixed nodes or movetime:** Stockfish's UCI_Elo was
  fitted on clock games, and "rating" means the engine as a whole,
  including its own time management, which no match had used before
  (D12's headline is a fixed 50 ms a move). A clock also exercises
  `timeman.cpp` for the first time in a match.
- **Why 60 + 0.6:** long enough for real chess (Horizon gets ~1–2 s a move
  early on, ~30× the 50 ms matches) and close to fast-test practice, while
  600 anchor games still fit in ~3 h. CCRL Blitz itself is 2 min + 1 s on
  its reference machine; going to 120 + 1 would double the cost for a
  smaller under-rating of Horizon, and the ±100 calibration error would
  still dominate.
- **Why 150 games a level:** that gives about ±50 per level and ±35 per
  engine combined, already well under the ±100 calibration error. More
  games would not make the answer more true.
- **The scout's games are kept**, not thrown away: the same levels at
  10 + 0.1 against 60 + 0.6 measure how much more Horizon gains from
  thinking time than limited Stockfish does.
- **If HorizonNN beats UCI_Elo 3190 by a wide margin** (above ~75%), the
  setting's ceiling can't place it. Next steps, to weigh: CCRL-rated
  open-source engines as anchors (e.g. Stash releases, the engine
  Stockfish's own calibration used), or full Stockfish at fixed nodes as a
  relative yardstick.

**Harness changes for it (G12):** `run_match.py --tc BASE+INC` (a
`clock MS+MS` go string; each side is charged from `go` to `bestmove`,
gets its increment, and loses on time if its clock runs out), a fix to read
only the `multipv 1` score (a limited Stockfish prints four lines), each
move's time in the game log (`ms`), `testing/anchor_rating.py` (rating per
level and combined), and `record_run.sh --no-render` (record now, draw
later, so clips do not take CPU from timed games). Smoke: ledger row 55.

**How it changes the plan (the one-week scope):** after the anchor, the
user chooses between (a) **lean**: at most one more self-play generation,
then M15 (the comparison and the showcase site), with v2/v3, most of M13
and M14 deferred; and (b) **v1**: the 1024-hidden, 8-output-bucket net,
~4–5 days, if the anchor shows HorizonNN well short of where the author wants
it. The recommendation comes with pros, cons and the anchor's numbers (D49).

**Showcase:** this phase is one of the most interesting in the project for
the public docs and the video: the first time the engines meet the
strongest program there is, and the first absolute number. Record all of
it, as it happens: every game file (`raw/g13-anchor-*.jsonl.gz`), a ledger
row per match, per-move times, the scout-vs-anchor time scaling, a study
page (`studies/rating-anchor.md`), a replay page of the best games, stories
(the first win against Stockfish at each level, the first loss, the time
scaling, how the ±100 works), clips of the live matches, and the
Classic-vs-NN gap measured two independent ways.

### D51 — Stop the training here: gen2 is the final net; no v1, no gen3; M15 next
**Date:** 2026-10-30 · **Status:** accepted (user's choice, G13)

**The choice:** the anchor (D50) put HorizonNN (gen2) at about **3198** and
HorizonClassic at about **2800** CCRL Blitz (±28 / ±41 statistical, ±~100
calibration; ledger rows 70–73, `studies/rating-anchor.md`). With those
numbers the author chose to **stop the strength work**: gen2
(`nets/gen2/final.hnn`, sha256 `5491c68f…72cb`) is the final net, M12 closes
with three v0 generations (gen0, gen1, gen2), and the next work is **M15**,
the comparison and the public showcase. The v1 net (SPEC 8.1: 1024 hidden,
8 output buckets), gen3, M13 (search Tier 3 + SPSA) and M14 (frontend
pages) are deferred, not cancelled.

What it rested on (the comparison the author asked for, G13):

- **Measured:** the targets are met (NN 3000–3300 ✓; Classic 2850–3050,
  ~50 short, inside the calibration error). Self-play gains have
  flattened: gen0 → gen1 +106, gen1 → gen2 +24 (+11 ± 16 at equal time,
  rows 56–57). Six times the clock gave gen2 only +42 against limited
  Stockfish (scout 3156 → anchor 3198).
- **Guessed (said so at the time):** v1 + gen3 overlapped, ~6–7 days, for
  about +15 to +60 over gen2 (centre ~+30), possibly ~0 if the bigger net
  is data-limited; gen3 alone +5 to +10. A +30 gain is the size of the
  anchor's statistical error and far under the ±100 calibration, so the
  headline rating would barely show it.
- **Stop now:** ~2–3 days to M15 and the site, no re-anchor needed (today's
  numbers are final), and the rest of the week for the showcase.
- D49's rule puts final strength first; the recommendation was v1 + gen3
  with a day-4 cutoff, flagged as close. The author weighed the week and the
  showcase above an unmeasured +30 and chose to stop.

**Consequences:** `data/bin/g14_1176c5d` with `nets/gen2/final.hnn` is the
engine M15 compares and publishes (from G16b, `data/bin/g16b_548f538`, one
line later: D55). The Play page's NN engine should load
gen2. Every published strength number cites ledger rows 70–73 with the
±100 caveat. If the project resumes, the next lever is v1 (D51's
estimates are the starting point, to be measured by SPRT against gen2).

### D52 — No 3-piece endgame solver in the engines; explore it in the showcase only
**Date:** 2026-10-30 · **Status:** accepted (user's choice, G13); supersedes D49's open "datagen rule vs own solver"

**The choice:** no endgame solver (K+R vs K, K+Q vs K) is written into
the engines, the datagen or the training labels. D48's rule (relabel the
lone-king records as wins, keep a tenth) stays as it is.

**Why (the measurement):** D49 said: replay the lone-king endings at
play-level budgets; if the nets convert them, the datagen rule is enough.
They do: at 100k nodes gen1 wins 209/223 and gen2 216/223; gen2 converts
all 65 K+R vs K even at 5k nodes (Classic 63/65), and its static eval now
slopes toward the corner (764 → 579 cp, where gen1 was flat). In real play
the endings are rare and already won: 13 of the 600 anchor games reached
K+R/K+Q vs K at all, and none failed to convert
(`raw/g13-three-piece-count.log`). Elo at stake ≈ 0.

(**G16 correction, D55:** that holds at fixed nodes. In 352 real games won on arrival at a table, 11 were drawn, most of the timed ones by a search bug.)

**Why (the author's reason):** to keep both engines genuine. What
HorizonClassic plays comes from its handcrafted evaluation and search, and
what HorizonNN plays comes from what the net learned. A perfect-knowledge
oracle, even a small one built with our own move generator, would make
part of their play neither. The same reasoning probably applies to
M16's Syzygy item; that is the author's call when M16 comes up.

**The showcase exploration (the author wants it):** the path not taken goes
on the site and in the video, as a counterfactual that never touches the
engines: what a solver would have given (exact distance-to-mate labels, a
few % of datagen compute, perfect play in those endings) against what the
nets learned without one. If it is built at all, it is a standalone,
showcase-only tool (our own move generator, no library, per the hard
rules) whose only job is to measure: how far gen2's moves in those
endings are from perfect play. It is planned as an M15 showcase item, not
a strength item.

### D55 — The mate stop draws won games on a clock: found by the G16 referee, fixed in G16b
**Date:** 2026-10-31 (G16, G16b) · **Status:** decided: fixed (`548f538`), the anchor not re-run

**The outcome (G16b, the author's choices):** fix it, keep 3198 / 2800 without
re-running the anchor, and re-run the two timed matches. Row 85 (50 ms) +541.1 ±
47.7, row 86 (10 s + 0.1 s) +552.1 ± 46.0, claimed-mate draws 8 → 0 and 12 → 0,
0 forfeits, mean think unchanged. Both are the headline numbers now; the Elo
rises are inside the error bars, so the gain is not established. `data/bin/g16b_548f538`
is the final engine, byte-identical to `g16_matestop`.

**How the plan changed:** the first answer to whether rows 74 and 75 had to be
re-run was no, because row 81 was the same match as row 74. That answer was
wrong: row 81's depths were 0.8 ply low, because the laptop was on battery (rows
82–84; `raw/g16b-power-history.log`). Once that was found, row 74 was re-run
(10 minutes), and row 75 too, since it was the fix's only test on a real clock.

The rest of this entry is as written in G16.

**What was found:** `search.cpp:761` ends iterative deepening on any mate
score unless `go depth` or `go nodes` was given. On a clock, a hash hit gives a
mate score at depth 1, and depth 1 can't see a repetition. gen2 reported a
forced mate and then drew by repetition in 12 of 1000 games at 10 s + 0.1 s
(row 75) and 8 of 1000 at 50 ms (row 74); 32 timed games in all. Node and depth
limits skip the line, so no playout, SPRT, datagen game or bench could see it.
The anchor had 0 of 227, so 3198 and 2800 stand. Details:
`studies/road-not-taken.md`.

**Correction to D52's evidence:** "the nets convert these endings" holds at
fixed nodes (gen2 100k mated all of them), and 13 anchor games were too few. In
352 real games won on arrival at a table, 11 were drawn. D52's choice is
unaffected: this is a search bug, a solver wouldn't be the fix, and the author's
reason (keep the engines genuine) stands.

**The candidate fix, tested only in a copy:** stop only when
`VALUE_MATE - |score| <= depth`, so a mate ends the search once the finished
iteration is deep enough to have seen it (`raw/g16-matestop.patch`). Row 81:
claimed-mate draws 8 → 0, +526.7 ± 43.8 → +539.0 ± 45.7 (inside the error bars).
Bench stays 3977846, and node-limited play is unchanged move for move, since
the line is only reached with neither limit set.

**The options:**

- **Fix it (recommended), as phase G16b.** Pros: people who download the
  engines play on clocks, where a won game can be drawn about 1 time in 100, and
  it reaches WASM's `movetime` too; the cost is about 1.5 h (the fix, a test,
  rows 74 and 75 again). Cons: it changes the "final" binary after D51, so the
  timed rows and the anchor describe the old one (0 of 227 says the anchor
  isn't affected, but it wasn't re-run); on a clock the patch spends time in won
  games that the old code saved, which row 81 can't measure.
- **Leave it and disclose it.** Pros: every published number stays exactly as
  measured. Cons: we'd ship a known bug that draws won games, on purpose.

**Measured vs guessed:** the counts and row 81 are measured. The mechanism is
read from the code and the logged depths, and row 81 tested it. The Elo gain is
not established.

---

### D59 — An iteration cut off by the clock keeps the move it has already proved better
**Date:** 2026-12-04 (G23) · **Status:** decided: fixed (`c0d126a`)

**The finding.** At 60 s + 0.6 s the anchor games showed thinks of 12–15 s
on single early moves. They were the hard limit, a quarter of the clock,
being hit. In the longest, depth 21 ended inside the soft budget, so depth 22
began. There the best move changed (f1g2 → d2d4), and the iteration cost 6.7×
the nodes of the one before. It ran into the hard limit, and by the old rule
**the whole iteration was thrown away**: the depth-21 move was played after
the search had refuted it. The rule did more harm late in games. The
clock settles near 2.45 s, where the hard limit is only about 1.17× the
soft one, and 62–74% of moves from the engine's 61st on ended this way.

**The rule now.** The previous best move is always searched first in an
iteration. Any later root move that raises alpha has therefore beaten it at
the new depth. When the clock stops an iteration, the last such move is
played, with an info line at that depth. If no move did, the previous
answer stands. Stockfish gets the same effect another way: it sorts the
partial iteration's root moves and plays the top one.

**Not changed, on purpose:** how long it thinks. A tighter hard limit
would change how the clock is spent across the game, and only an SPRT can
judge that. The constants moved to `params.h` unchanged, so it can be tuned
later. Bench stays 3977846, because a depth-limited search never aborts.

**Measured:** **+33.7 ± 21.9 Elo** in 300 games, gen2 with the fix against
gen2 without, 60 s + 0.6 s, with the same clock use on both sides (mean
think 1,433 vs 1,432 ms). Ledger row 87, `studies/time-management.md`.
Numbers measured before the fix (rows 70–86) used the old rule on both sides.

## The record and the site

How the work was kept and shown: the stories, the footage, this site, and
the engines people can use.

### D46 — The public docs are a learning showcase; stories and games are collected as they happen
**Date:** 2026-10-26 · **Status:** accepted (the author's request; applies to all their projects)

The docs site (M15, `docs/public/`) should be **entertaining, insightful
and technical**: something a non-technical chess fan enjoys and an ML or
systems engineer learns from. So the material is collected during the work,
not reconstructed at the end:

- **`docs/showcase/`** (tracked): `stories.md`, the story bank, and
  `games.md`, games checked by hand. Each entry has three layers: a hook
  for the fan, the mechanism and numbers for the technical reader, and
  links to the evidence (ledger row, raw log, game file). No evidence, no
  entry. The same honesty rules as `docs/results/` apply.
- **Every phase close adds to it**: any
  surprising result, bug, failed idea or game from the phase. Completed
  phases were mined on 2026-10-26 (M0–G9).
- **Game files a story cites are kept**: match `--games` files and datagen
  samples go to `docs/results/raw/` as `.jsonl.gz` when their phase
  closes.
- **`testing/find_stories.py`** lists candidates in a games file
  (highlights, underpromotions, long sacrifices the winner believed in,
  collapses, mates by a pawn, a king or castling). It only reads FENs and
  move strings (D21), and every candidate is checked by hand before it is
  written up, because a material count cannot tell a sacrifice from a
  trade in progress on its own.

Rejected: writing the site at M15 from the studies alone. The studies are
written for the record, and the moments a reader would enjoy most (a
particular game, a wrong-looking number that won) get lost unless someone
keeps them at the time.

### D47 — Video footage is recorded headless from the terminal and drawn in one house style
**Date:** 2026-10-26 · **Status:** accepted (the author's request)

The author plans a YouTube video about the project, in the Sebastian Lague
style (no camera, no presenter; generated visuals and screen material, an
AI or cloned voice), entertaining for a chess fan and instructive for an ML
or systems engineer, like the docs (D46). Moments that happen once (a run
at full tilt, a live viewer, a net beating the last) are recorded while
they happen:

- **`testing/record_run.sh NAME SECONDS -- COMMAND`** runs the command
  under `asciinema rec --headless` in a pseudo-terminal (140×34 by
  default; `--below CMD` adds a strip under it via tmux), then
  **`testing/render_cast.py`** replays the bytes through pyte and draws
  each change with Pillow: 2560×1440, 30 fps, JetBrains Mono, a fixed dark
  theme, chess pieces drawn larger. Each frame lasts exactly as long as
  the terminal showed it, so clips run in real time. H.264 (CRF 16) by
  the Windows ffmpeg under WSL, since Fedora's ffmpeg has no libx264.
- **The `.cast.gz` source is tracked** in `docs/showcase/recordings/`
  (tens of KB a clip) and indexed in `recordings.md`; the `.mp4` lives
  outside git (`HORIZON_MEDIA_DIR`)
  and can be drawn again from the source at any time.

- **Past phases are replayed from their archived files**, never mocked:
  `train/watch_train.py --replay SECONDS LOG` (a time-lapse of a finished
  training log; the launcher stamps only starts and stops, so epochs are
  spread evenly between them) and `train/watch_gpu.py --replay CSV` /
  `--sweep LOG` (recorded `nvidia-smi` samples; a workers sweep). Each
  replay says so in its header, and its row in `recordings.md` says what
  it replays.

Rejected: **screen capture** (ffmpeg gdigrab, OBS). Tried 2026-10-26: the
laptop locked itself twice while the author stood back, which blanks the
capture, and anything moved over the window would be recorded. **VHS**
(headless browser terminal): measured too slow in WSL, 15 s of real time
became 6.6 s of video at 1920×1080 and 4.3 s at 2560×1440, so footage came
out sped up. **agg** (asciinema's GIF renderer): not packaged in Fedora,
and GIF limits colour.

### D53 — The showcase site: Astro, Cloudflare Pages from a private repo, web-size clips, and it carries its own evidence
**Date:** 2026-10-30 (G15) · **Status:** accepted (the author's choices)

The plan is `docs/showcase/site-plan.md`; the video's is
`docs/showcase/video-shotlist.md`. Four choices, each put to the author with
pros, cons and a recommendation (D49):

- **Form: Astro, a custom layout** (recommended). Long-form MDX chapters
  that read as stories, not a manual; the existing React board
  (`web/src/board/`) as an inline island; node and Vite already in use for `web/`.
  Rejected: MkDocs Material (fastest, but reads as a manual, and boards
  only as iframes), plain HTML (every chapter converted by hand).
- **Hosting: Cloudflare Pages, the repo stays private** (the author's
  choice; the recommendation was public repo + GitHub Pages, because
  every story's evidence links would then resolve for free). Built
  locally and uploaded with `wrangler pages deploy`, so no CI and no mp4s
  in git. Rejected: GitHub Pro Pages on the private repo (~$4/month, same
  dead links).
- **Clips: web-size mp4s on the site** (the author's choice; the
  recommendation was asciinema-player from the tracked `.cast.gz`, 1.1 MB
  in all). Re-encoded from the 1440p masters (207 MB for 29 clips) to
  1080p, last-frame posters; Cloudflare's 25 MiB per-file limit is checked
  after encoding. Rejected: YouTube embeds (would publish the raw footage
  before the video, adds tracking).
- **Evidence: the site carries it** (recommended). Follows from a private
  repo: `docs/results/` is copied in and rendered, every cited source file
  becomes a read-only page, and the cited decisions are published from a
  tidied, tracked `docs/showcase/decisions.md`. A build check fails on any
  evidence link that doesn't resolve. Local paths and user names
  are redacted in the copy, never in the originals. Rejected: results
  only (the code-backed stories could not be checked), deciding later.

**Since (G17):** the author kept the house style for the site (the dark
palette and JetBrains Mono of the clips, Inter for the prose), with
"Under the hood" open on wide screens and closed on phones. It is built on
Astro 7 and node 22, because the last Astro line on node 20 carried
published security advisories.

### D54 — People can use the engines: Play in the browser (WASM), and both engines as UCI downloads
**Date:** 2026-10-31 · **Status:** accepted (the author's choices); supersedes D7 in part; extends D53

**What was missing.** D53's site is static and shows recordings only. It
had no way to play Horizon, and the local `web/` app can't be published
as it stands: it needs the backend, offers only Classic (`/api/engines`
has no NN row) and watches an engine against itself only.

**The choices:**

- **Play in the browser, on the site, through WebAssembly** (recommended).
  Both engines, plus Classic vs NN live. It runs on the visitor's machine,
  so hosting stays free and nothing has to scale.
- **Both engines as downloadable UCI engines** (the author's own addition),
  so people can match them against themselves or other engines in any
  chess GUI, with a site page that makes trying it easy.
- **Rejected: a Lichess bot** (the author set it aside; the downloads cover
  what they meant by playing other engines). **Rejected: a hosted
  backend** (paid always-on server, deployment still to build, 8 engines at
  once by default). `web/` stays a local tool. M14 stays deferred.
  (Since 2026-11-03 `web/` is retired: the site is the project's browser
  face, and the Play page builds its own controls.)

**Why D7's objection no longer holds (measured 2026-10-31):**
`nets/gen2/final.hnn` is 790,987 B (451,241 B gzipped), not the 20–50 MB D7
planned for, so the full final net ships and there is no "small demo net".
`data/bin/g14_1176c5d` is 351,784 B. The engine stayed single-threaded
(Lazy SMP is still owed), so a browser costs it no threads.

**How it is built (decided here; the phases carry the detail):**

- **No threads in WASM.** One search runs synchronously inside a Web
  Worker and ends by its own `nodes`/`movetime` limit. Abandoning a search
  means killing the worker. No SharedArrayBuffer, so no COOP/COEP.
- **The engine stays the one rules authority (D5).** The page gets legal
  moves and SAN from `moves` and the game's end from `status`. No chess in
  TypeScript.
- **The hard rules apply to WASM as to any path:** perft, `bench 13` =
  3977846, and `nnue_parity_test`, including any new SIMD128 path.
- **Levels are defined in nodes, not time,** so a level plays the same in
  a browser, on a phone and natively. They need `MultiPV` and SPEC 12's
  `Skill Level`, off by default so bench doesn't move. A label such as
  "about 1500" is printed only if measured. Stockfish's `UCI_Elo` stops at
  1320, so anything weaker can't be anchored that way and says so.
- **Two named release binaries,** `HorizonClassic` and `HorizonNN`. The
  net is embedded and NN starts in NNUE, so a GUI user never meets the
  `EvalFile`-before-`EvalMode` trap (G13). Dev builds are unchanged.
- **Portable, not native, release builds:** `HORIZON_NATIVE=OFF`
  (x86-64-v3 baseline), PEXT off unless its measured speed justifies a
  second build (it crawls on Zen 1/2), statically linked. Windows x64 and
  Linux x64 at least.
- **Stockfish is never bundled.** The guide tells people where to get it.

**The licence is MIT (the author's choice, 2026-10-31):** `LICENSE` at the
repo root, copyright Tahir Mohammedaman. MIT asks only that the notice
travels with copies, so every download archive carries `LICENSE` and the
site shows it for the `.wasm`. It requires no source release, so the repo
can stay private (D53).

**Open (G21):** whether macOS gets a build.

**Guessed, not measured:** browser speed and the Elo it costs (G18 measures
both). Nothing here touches the engines' published ratings, which remain
the native ones.
