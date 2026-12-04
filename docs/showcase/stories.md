# Story bank

In project order. Each entry: **the hook** (for the chess fan), **under the
hood** (for the technical reader), **evidence**. See [README](README.md)
for the rules. Entries up to G9 were mined from the studies and the
session record on 2026-10-26; M0–M9 were mined again on 2026-10-30 (G15).

---

## Rules and bugs

### Magic numbers, found once

**The hook.** To know where a rook or a bishop can go, the engine uses a
trick that really is called *magic*. Each square has a special 64-bit
number. Multiply it by the pieces standing in the way, keep the top few
bits, and you get the page of a lookup table where the answer is already
written. Nobody knows a formula for these numbers. You find them by trying
random ones until one works. Horizon used to do that search every time it
started, which took 166 milliseconds. Now the numbers are found once and
written into the source code, and setting up the tables takes 6 ms.

**Under the hood.** A rook on a1 has 12 squares whose occupancy matters,
so 4,096 blocker patterns. A magic is good if `(blockers × magic) >> (64 −
12)` sends every pattern to a slot holding the right attack set, with
collisions allowed only between patterns that give the same answer. The
constants live in `magic_numbers.h` (regenerate with
`scripts/gen_magics.sh`). If an embedded constant ever fails its collision
check, the engine falls back to the search, so a bad constant costs speed,
not correctness. `attacks_test` compares the tables against a sliding
attack written independently, over every occupancy subset. The reason
written down at the time (D15) was the test harness, which would start
engines over and over. The harness built the next day starts three
engines per worker and reuses them for every game, so that reason mostly
went away. The saving still applies to every one-shot command (`perft`,
`bench`, each CI test binary). Measured today, a full start, `uci` and
`quit` through a pipe takes 0.02 s of wall time. On CPUs with a fast PEXT
instruction a compile-time option gathers the bits in hardware instead of
multiplying (D14). Both builds give the same bench signature.

**Evidence.** `engine/include/horizon/magic_numbers.h`,
`scripts/gen_magics.sh`, `tests/attacks_test.cpp`; D14, D15;
[`raw/g15-perft-and-startup.log`](../results/raw/g15-perft-and-startup.log)
([script](../results/raw/g15-perft-and-startup.sh)).

### Two characters that hid every header

**The hook.** Early on, every one of the engine's header files vanished
from version control, with no error. The cause was one line in the file
that tells git what to ignore: `horizon`, meant for the compiled program.
It also matched the folder `engine/include/horizon/`, where all the
headers live. The fix was two characters: `/horizon`.

**Under the hood.** An unanchored `.gitignore` pattern matches a name at
any depth, files and directories alike. The fix anchors it to the repo
root, and a comment in `.gitignore` explains why, so nobody "tidies" it
back. The same days produced its C++ cousin: `Bitboard | Square` was
overloaded but `Square | Bitboard` was not, so `SQ_B2 | bb` quietly turned
the square into the integer 9 and OR-ed in the *index*. Both were silent:
nothing crashed, the wrong thing simply happened.

**Evidence.** `.gitignore` (the "Anchored to the repo root" comment);
`engine/include/horizon/bitboard.h:87` (the reversed-operand overload).

### Counting to 3,195,901,860

**The hook.** How do you check that a program knows every rule of chess:
castling, en passant, promotion, never walking into check? You make it
count. From the starting position there are 20 legal first moves, 400
positions after one move each, 8,902 after three plies, and
**3,195,901,860 after seven** (four moves for White, three for Black).
Other programs worked these numbers out long ago and they all agree. Get
one rule slightly wrong and some count, at some depth, comes out
different. Horizon's counts are exact. On one core of a laptop, seven
plies takes **10.8 seconds**. The counts are so sensitive that they caught
a mistake made during this write-up: a standard test position typed in
with one black pawn missing gave 213,222,679 where the published answer is
193,690,690.

**Under the hood.** *Perft* (performance test) walks the full legal move
tree to a fixed depth and counts the leaves. Horizon checks the six
Chess Programming Wiki positions and the TalkChess edge cases at their
published depths, with the hash table on and off. Agreement between the
two says the Zobrist key really is a function of the position, which the
transposition table relies on. A count is a checksum, though, and two
errors can cancel. So a second move generator was written from scratch
for the tests: a plain 8×8 array with no bitboards, which decides
legality by making the move and asking whether the king is attacked.
It is compared with the engine move by move, node by node, to depth 3.
The `horizon perft` command uses no hash table and counts the last ply's
moves without playing them: 297.5 M leaves per second here, and
Kiwipete's depth 5 in 0.57 s. "Perft gates everything" is a project rule,
and still perft passed while the castling bug below was live, because
no published position has the enemy king where that bug needs it.

**Evidence.** `tests/perft_test.cpp` (the counts), `tests/movegen_test.cpp`
(the reference generator), `engine/include/horizon/perft.h`;
[`raw/g15-perft-and-startup.log`](../results/raw/g15-perft-and-startup.log)
(timings, and the typo).

### The referee who doesn't know the rules

**The hook.** Engine matches need a referee to check every move and say
when the game is over. Horizon's referee knows no chess at all. It asks
the engine. Before each move it asks a third copy of the engine for the
list of legal moves, and checks that the move played is on it. After
each move it asks whether the game has ended. The first game played this
way went 206 half-moves and ended in checkmate. It is why "zero illegal
moves" in the results is a measurement, not a hope.

**Under the hood.** One rule set, in the engine, used by everyone (D5):
legal moves come from the referee's `perft 1` (the divide output *is* the
legal move list), and the terminal state from a `status` command that
reports checkmate, stalemate and the three draw rules (D18). The harness,
the backend and the web page all ask the engine, so none of them can
disagree with it, and "no chess libraries" holds outside the engine too.
The design paid for itself quickly. When the castling bug made the
engine crash, the harness printed the exact game. The opening books are
random walks drawn by the referee and screened by its own search (D28).
The web page works the same way: it reads only which piece stands where
from the position string. The engine gained a `moves` command because
writing a move in chess notation (SAN) requires knowing every legal
move, and that would have been a second rules engine in the browser.

**Evidence.** `testing/horizon_testing/match.py`, `pool.py`; D5, D18, D21;
[`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md).

### The castling move that forgot it gave check

**The hook.** About once in 700 games the engine crashed in the middle of
a game. The cause was castling. When a king castles, the rook jumps to the
other side of it, and sometimes that rook lands giving check along the
back rank. The engine didn't notice. So the opponent, not knowing it was
in check, made an ordinary move, and the next move captured its king, which
chess doesn't allow, and the program fell over.

**Under the hood.** `gives_check(O-O)` looked the rook's destination up in
a table of checking squares computed *before* the move, with the king still
on e1. A rook check along the first rank runs through the square the
castling itself empties, so the table said no. `do_move` trusted the flag
to set the checkers bitboard, the opponent generated non-evasions, `legal()`
let them through (it only tests pins for non-king moves), and the king was
captured. Perft, the standard move-generation test, was exact on every
published position, because in all of them the enemy king is on the far
rank, where a castled rook can only check down a file. Found by playing
1500 games, then pinned down by a reference generator that decides legality
by making the move and asking whether the king is attacked.

**Evidence.** [`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md)
(the first row); the regression test is `tests/position_test.cpp:237`.

### The engine that played two moves late

**The hook.** In about one game in 600, and never the same game twice, the
engine started playing nonsense. It hadn't gone mad. It was answering the
question before last. It had said its move twice, the referee took the
second copy as its answer to the *next* question, and from then on every
move it played was meant for a position two plies old.

**Under the hood.** Two threads wrote to `std::cout` without a lock: the
search thread (`info`, `bestmove`) and the main thread, which answers
`isready` at once, as UCI requires. And `std::cin` is tied to `std::cout`,
so every `getline` flushed from the main thread, and the race fired on
every command read. The output was duplicated, not corrupted. The fix was
one mutex and `cin.tie(nullptr)`. The harness now checks "one `go`, one
`bestmove`": the broken build breaks it **703 times in 337 games**, the
fixed one **0 times in 1400**.

**Evidence.** [`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md)
(the second row); D23.

### Drawn one move too early

**The hook.** The improved engine (M4) looked only modestly better than the
old one, +91 Elo. The search was fine. The rule for draws by repetition
fired one move early, so games the new engine was winning were being
called drawn. With the rule fixed, the same comparison gave **+248**.

**Under the hood.** Threefold repetition is easy to get off by one, and an
early draw doesn't crash anything. It just pulls every result towards 50%.
The equal-time measurement taken before the fix (+89 ± 17) is still owed a
re-run.

**Evidence.** [Ledger](../results/ledger.md) rows 1–2;
[`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md)
(the third row).

### Thirty-five pieces on a chessboard

**The hook.** A chess game starts with 32 pieces and can never have more.
The Lichess evaluation database, 409.7 million positions analysed by
Stockfish, has 11,639 positions with 33 to 63 pieces on the board. They come
from the analysis board, where people set up whatever they like. One of them
crashed the first GPU training run.

**Under the hood.** The packed training record holds at most 32 pieces as
4-bit codes in 16 bytes. `Position::set` accepted the illegal setups, and
`horizon pack` wrote the extra nibbles past the end of the field, past the
whole 32-byte struct from 40 pieces up. Epoch 1 missed the bad record by
luck of the shuffle, and epoch 2 hit it. Now `pack` refuses them and counts
them, and a test feeds it a 33- and a 40-piece FEN.

**Evidence.** [`studies/nnue-groundwork.md`](../results/studies/nnue-groundwork.md),
"A data bug found by the first CUDA run"; [`datasets.md`](../results/datasets.md), "Correction".

---

### The film that lasted a tenth of a second

**The hook.** The project films its own runs for a video, by recording
everything a program prints and drawing it frame by frame. Overnight, the
script filmed gen1 passing its correctness test. In the morning the video
was 11 KB, and it showed two lines of the test tool's greeting and nothing
else. The test hadn't failed. It had *passed too fast to film*: about 50
milliseconds, start to finish.

**Under the hood.** The recording (an asciicast) was complete: all 13
assertions, 0 positions different from the reference, `Status: SUCCESS!`.
The renderer samples the screen at 30 frames a second and draws a frame
when it changes, but it stopped at the last *tick* at or before the last
output, so anything printed in the final 33 ms was never drawn. For a
two-minute clip that loses an invisible sliver; for a 50 ms run it loses
the whole result. Of 15 recordings, 11 had output after their last drawn
frame; in the long clips that's at most the last 33 ms. The fix draws the final
screen at the end. That exposed a second bug: in two-pane (tmux) clips
whose programs ended early, the true last screen is tmux's exit, a blank
screen and `[exited]`. The old renderer had skipped it by luck of timing.
Now a clip ends where the program leaves the terminal's alternate screen.
One more: when the top pane's program finished, tmux closed that pane and
the other took its place, so the G11 promotion probe ended showing only
gen0's numbers. Panes now stay up until time is up (`remain-on-exit`). Each
fix has a unit test that fails without it. No run was repeated: the clips
were redrawn from the recordings already on disk. Only the probe, two
seconds of single-threaded work, was filmed again.

**Evidence.** `testing/render_cast.py`, `testing/test_render_cast.py`,
`testing/record_run.sh`; `recordings.md`, rows `g11-parity`,
`g11-promotion-probe`, `g11-promotion-probe-held`.

## Search

### Five tricks, worth more together than apart

**The hook.** A chess engine looks at far fewer moves than people imagine.
It finds them by skipping most of the tree. Horizon's M5 search added five
classic ways of skipping and got **+350 Elo** stronger. Switch any one of
them off, though, and the rest pick up most of the slack. Measured one at
a time they add up to only +192.

**Under the hood.** One binary, every technique behind a UCI switch, 500
games each at 20k nodes. Late-move pruning +87, reverse futility +64,
null move +40, futility +13, LMR −12. Single-feature ablation understates
every feature, because the others compensate. Node counts at depth 7: M3
72.4M, M4 11.6M, **M5 198k**, 365× fewer than M3. NPS fell from 13.4M to
~1.0M, because each node does more work.

**Evidence.** [`studies/m5-search-ablation.md`](../results/studies/m5-search-ablation.md); ledger rows 3–8.

### A prediction that came true

**The hook.** One of the five tricks, late-move reductions, made the engine
*weaker* (−12). It stayed in anyway, with a written prediction: it would
start paying once the engine knew more chess than just counting material.
After the handcrafted evaluation and its tuning, the same switch measured
**+35.3 ± 14.6**. That's a 47-Elo swing from a change that touched no search
code at all.

**Under the hood.** LMR searches late moves shallower, trading depth for
breadth. With a material-only evaluation there is little to trade on: most
quiet positions score the same. Futility was in the same position. It went
from +13 to +9.3 ± 6.7, which took **7142 games** to resolve, more than any
500-game match could. Prediction written at M5, confirmed by SPRT at M9.

**Evidence.** [`studies/m5-search-ablation.md`](../results/studies/m5-search-ablation.md), "the prediction checked"; ledger rows 34–38.

### The mirror image that took three times as long

**The hook.** Two endgames, each a mirror image of the other: a king and
rook against a lone king, the same mate in two. The engine scores both at
exactly the same value. In one it finds the mate in two by looking four
half-moves ahead. In the mirror image it needs **eleven**. Along the way it
finds a mate in three at depth 5 and keeps it, because the faster mate
is hidden from it until depth 11. And until a test caught it, the engine
didn't even keep looking: it stopped searching the moment it saw any
mate.

**Under the hood.** Two separate things. First, the early stop: iterative
deepening quit at the first mate score, on the reasoning that a forced
mate can't be improved on. A shorter one can, and the pruning that makes
the search fast is exactly what hides it. Now `go depth 12` means twelve,
which matters because fixed depth defines the bench signature and many of
the tests. Second, the asymmetry. The evaluation is mirror-symmetric (a
test checks it on fifteen positions), but the order the moves are
generated in is not. Ties between equally good moves break differently,
and with pruning, a different order means a different tree. The test
pins both depths, 4 and 11, with the reason in a comment. The bug was
found in M7: a mate test that had passed since M3 failed under the new
evaluation.

**Evidence.** `tests/search_test.cpp` (the two mate cases, and "search
completes the depth it was asked for, mate or not");
[`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md), Engine.

---

## Teaching it chess by hand (HorizonClassic)

### Knowing where pieces belong is worth 337 Elo

**The hook.** The first thing the handcrafted evaluation learned was simply
which squares each piece likes: knights in the centre, rooks on open
files. That alone was worth **+337 Elo**, more than mobility, pawn structure
and king safety put together.

**Under the hood.** Piece-square tables take the engine out of a regime
where nothing else can be measured: without them a knight on e5 and one on
a1 are worth the same, so every later term would be judged in positions
reached by accident. A better evaluation also made the search *cheaper*.
The bench went from 4.02M nodes to 3.19M at the same depth as the
evaluation learned to tell positions apart. Each of the four groups was
its own SPRT. The gate (+250 over material-only) was accepted in **120
games, all 120 ending in checkmate**.

**Evidence.** [`studies/m7-classic-eval.md`](../results/studies/m7-classic-eval.md); ledger rows 11–17.

### King safety made it 255 Elo worse

**The hook.** Adding "keep your king safe" made the engine **255 Elo
weaker**. There were two bugs. A safety limit was reached in almost every
ordinary middlegame, so it was no longer a safety net but a big random
number. And the most common pawn shield there is, a pawn right in front of
the castled king, scored zero.

**Under the hood.** Both kings' danger exceeded the cap, so two values
that should have largely cancelled were each clipped to 600: a rook's worth
of swing out of nothing. "A cap is a backstop against the impossible; once
it is routine it is a constant with a sign." The shelter table was written
one slot low. The same code also had a `1ULL << 64`, undefined behaviour,
whenever the black king stood on rank 8, which is to say in the starting
position. The mirror-symmetry test caught it on its first run. Fixed, king
safety measured **+50.5 ± 17.6**.

**Evidence.** [`studies/m7-classic-eval.md`](../results/studies/m7-classic-eval.md), "King safety went in twice"; D30, D31.

### The tuner that believed a hundred positions

**The hook.** Automatic tuning of the evaluation, fitting about 950 numbers
to the results of 1.18 million positions, made the engine **199 Elo
weaker**, while every statistic said it was improving. It had taken a few
rare situations, seen in a hundred positions each, completely at their
word.

**Under the hood.** Texel tuning minimises the error between
`sigmoid(K·eval)` and the game result, and the error fell a smooth 8.9%.
Adam normalises each parameter's step by its own gradient. A weight that
fires in a hundred positions has a tiny gradient *because the evidence is
tiny*, and Adam divides that out. `Storm[1]` went from −20 to +191. The fix
was support-aware steps (√support, a minimum support, a held-out split by
game). Even then the fit overshot, and applying it at **half strength** was
best (+49). A test with 4.4× more data left the optimum shrink exactly
where it was, so the overshoot is *bias* in the proxy, not variance (D37).

**Evidence.** [`studies/m9-tuning.md`](../results/studies/m9-tuning.md), Part 1; D33, D37.

### The number that looked like a bug and won

**The hook.** One tuned value looked plainly wrong. It *rewarded* an enemy
pawn that had marched right up next to your king. Two separate datasets
produced it to within one point. It was tested anyway: the "wrong" value
against the sensible-looking one. **The "wrong" value won**, by 8 Elo over
8726 games. It made sense once someone looked at what the feature
measured. A pawn that far forward has already passed your shield. It can't
open a file, your king usually blocks it, and it is a target. Stockfish's
tuned table has the same sign.

**Under the hood.** A lesson about reading fitted parameters: when a
weight looks wrong, check what the feature actually measures before
reaching for a statistical explanation such as collinearity. Two
independent fits agreeing to within one centipawn was the data being
consistent, not a warning. The one whole-position test "downstream" of it
turned out to use a position with no black pawns at all.

**Evidence.** [`studies/m9-tuning.md`](../results/studies/m9-tuning.md), "Storm[1]: the anomaly that was not"; D38, D39.

### The bitboard nobody read

**The hook.** Tuning hit a ceiling at +37 Elo. The jump came from two
ideas the tuner couldn't invent: noticing threats (+53) and understanding
passed pawns (+42). The passed-pawn information had been computed on every
move since M7 "for the terms that want it". Nothing had ever read it.

**Under the hood.** A converged tuner is a statement about the feature
set: it can only weight features that exist. Two datasets 4.4× apart
converged on the same Elo. The gate went +38 (rejected) → +78 with threats
(rejected) → **+112.6 ± 8.1** with passed pawns (accepted over 5810 games).
The tuning itself was SPSA over 46 search scalars, 32,000 games in 84
minutes. It proposed three single-digit changes and failed its own SPRT
(−6.7).

**Evidence.** [`studies/m9-tuning.md`](../results/studies/m9-tuning.md), Parts 2–5; ledger rows 38–45.

---

## Measuring honestly

### Stopping as soon as you know

**The hook.** Is a new idea worth keeping? The old way was to play 500
games and see. That took twenty minutes and often ended with "can't
tell". Horizon's referee now keeps score as it goes and stops the moment
the answer is clear either way. The first time it ran, on the null-move
trick, it stopped after 1,276 games with **+46 Elo, accepted**. The old
500-game test had said +40 ± 28: the same answer, but too blurry to act
on. Once the test ran on every core, a thousand games took **107
seconds**.

**Under the hood.** A *sequential probability ratio test* (SPRT): after
each pair of games, compare how likely the results are if the gain is 0
Elo against 5 Elo, and stop when the log-likelihood ratio crosses ±2.94
(5% error each way). Games are scored in pairs (one opening, each colour
once), five outcomes a pair, the *pentanomial*, because a pair is the
independent unit and single games are not (D26). A wrong LLR still prints
plausible numbers, so the statistics were checked by simulation: 1,000
tests per setting against a known truth gave error rates of 4.3% and 4.0%
against a nominal 5%. Throughput went from 0.42 to 2.8 games a second.
Part of that came from ten workers. The rest came from fixing the tuning
build, which had been compiled with no optimisation at all (D27). One
piece nobody planned turned out to matter most: an ordinary process pool
can't stop early, because its feeder hands out every task at once, so
`pool.py` was written to stream pairs and stop when told.

**Evidence.** Ledger rows 6, 10 and 17 ([`ledger.md`](../results/ledger.md));
[`results/README.md`](../results/README.md), "Method";
`testing/horizon_testing/sprt.py`, `pool.py`, `testing/test_stats.py --slow`; D26, D27.

### Exactly 50%: the experiment that measured nothing

**The hook.** Two careful 500-game experiments came back at exactly 50.0%,
with every pair of games a mirror image. That looked like "the feature does
nothing". In fact the feature had never been switched off. The program
quietly ignored the setting, and the experiment pitted the engine against
itself.

**Under the hood.** Tunables are UCI options only in a `HORIZON_TUNE`
build. A plain Release build accepted `futility_max_depth=0` and ignored
it. The signature is now a rule: an exact 50% with the whole pentanomial in
the LW/DD bucket means the two sides are identical. Its cousin was the
"tune" build that CMake compiled with **no optimisation at all**, 11.6×
slower, because `tune` is not a build type it knows (D27). It cost more
wall time than any bug.

**Evidence.** [`studies/m5-search-ablation.md`](../results/studies/m5-search-ablation.md), "A measurement that silently measured nothing"; D27.

### Random openings aren't fair

**The hook.** To get variety, engines start games from random openings.
But random moves are bad moves. **39%** of random eight-ply walks (four
moves each) are already lost for one side, and unscreened walks in self-play scored
**60%** for White. Horizon screens every opening with a quick search and
throws away anything worse than ±1.5 pawns, which brought White's share
down to **51%**. The screen re-draws about one walk in three.

**Under the hood.** Paired openings (each opening played twice, colours
swapped) cancel the bias in matches. Self-play training data has no pair,
so a biased opening becomes a biased label. A fixed book was not an option
either. At fixed nodes the search is deterministic, so 3000 book lines
would give at most 3000 distinct games across 200M positions.

**Evidence.** [`results/README.md`](../results/README.md), "Openings"; timeline "Datagen throughput probe (G7)" and "gen0 self-play datagen (G8)"; D44, D45.

### Testing the testers

**The hook.** How do you know the referee would catch a cheat? Horizon has
a deliberately broken engine. It plays illegal moves, answers twice, or
crashes, on demand, and every detector in the harness has to catch it. The
statistics were checked the same way. A thousand simulated tests per
setting showed the SPRT is wrong 4.3% and 4.0% of the time, against the
promised 5%.

**Under the hood.** "An untested detector is not evidence of anything; it
is just as likely to be silently disabled as the bug is to be absent."
`misbehaving_engine.py` (illegal / duplicate / crash), and since G9
`scripted_score_engine.py`, a proxy that plays the real engine's moves but
reports scripted scores, which drives the adjudication tests. Mutations
(a missing colour flip, a one-sided verdict, each threshold moved by one)
were all caught.

**Evidence.** [`results/README.md`](../results/README.md), "Method"; `testing/test_harness.py`.

### Throwing away the evidence to report it

**The hook.** The referee had two bugs of its own. Its tests found both
before any result depended on them. In the first, game results were
filed under the wrong opening, so the score was right but no game could
be replayed. In the second, when every engine crashed, the referee
announced "the engines crashed" and threw away the crash reports it had
already collected. It destroyed the evidence in order to report that
there was some.

**Under the hood.** `iter_pairs` yields in *completion* order, and the
worker used its own counter as the opening index. Paired openings make
the score order-independent, so nothing numeric looked wrong. The fix
returns the index a pair was played from. The second: when all workers
died, the pool raised an exception and the collected failure reports
went with it. Both were caught by `test_harness.py`, which drives real
engine processes and a deliberately broken one.

**Evidence.** [`studies/bugs-found-by-playing.md`](../results/studies/bugs-found-by-playing.md),
"Harness and tooling"; `testing/test_harness.py`.

### The logs that were wiped overnight

**The hook.** At the end of the classical engine's last milestone, the
detailed logs of eight experiments were written to a temporary
folder. The folder was cleared when the session restarted. The final
scores survived only because they had been printed in the conversation.
Three of those runs' wall times are now "not recorded" for good. From
that day on, every measurement has been written to a permanent results
record the same day it is made, and that record is what this site is
built from.

**Under the hood.** The surviving summaries were copied verbatim from the
transcript into `raw/2026-09-21-m9-close-summaries.txt`, each with the
command that produced it and the binaries' bench signatures. That's the
reason the ledger has a wall-time column with honest gaps in it. The rule
since: raw output goes to `docs/results/raw/` or `data/`, never only to a
scratch directory; every match is a ledger row; long jobs go in the
timeline with their machine and duration; and a number that wasn't
measured is written "not recorded", never estimated.

**Evidence.** [`raw/2026-09-21-m9-close-summaries.txt`](../results/raw/2026-09-21-m9-close-summaries.txt);
[`results/README.md`](../results/README.md); [`ledger.md`](../results/ledger.md) rows 38–45.

### The draws that were really a win and a loss

**The hook.** The results table said the neural net had lost 15 of its
1000 games against the handcrafted engine. It had lost 29. Every
match result came with a line like "+932 =53 −15", and that line
quietly turned some wins and losses into draws. The Elo numbers were never
affected. Only the part a person reads first was wrong.

**Under the hood.** Horizon scores openings in pairs (each opening once
with each colour) and keeps the five-bucket *pentanomial* count per pair:
0, ½, 1, 1½ or 2 points. The Elo and its error bar come from that
distribution, correctly. The "+w =d −l" line was then reconstructed from
the buckets, but the middle bucket (1 point) holds both "win one, lose
one" and "draw both", and the reconstruction split it half and half. In a
lopsided match most 1-point pairs are a win and a loss (each engine wins
with White), so draws were counted roughly double. The code's own comment
called it "lossy on purpose", but the ledger copied it as fact. Found in
G14 when a tally of Classic's wins from the games file said 20 and the
summary said 11. Fix: count the games themselves (`25cab07`); every row
with an archived games file was recounted (rows 52–73, e.g. the anchor's
gen2 vs Stockfish 3006, "+92 =44 −14", is really +101 =26 −23). The
ratings, recomputed from the same files, are identical.

**Evidence.** [`raw/g14-recount.log`](../results/raw/g14-recount.log)
([script](../results/raw/g14-recount.py)), the note at the top of the
[ledger](../results/ledger.md); test `SummaryTest` in `testing/test_harness.py`.

---

## The neural net

### A net that learned from Stockfish's homework

**The hook.** The first neural network was expected to be *weaker* than
the hand-tuned engine. The plan said to be patient, since nets get
better through self-play. It came out **+366 Elo stronger** at equal time,
winning 848 of 1000 games and losing 65. It wasn't a harness mistake.
Against itself it scores exactly 50%, and with the sides swapped the
result mirrors.

**Under the hood.** gen0 is 768→512×2→1 with SCReLU, trained for 200 epochs
(20B positions) on 242M Lichess positions labelled by Stockfish. So it is a
*distillation* of a far stronger evaluator, which a few dozen hand-tuned
terms can't match. It is no slower either: 3,643 vs 3,690 knps on AVX-512,
1.01×, so equal time (+366) and equal nodes (+348) agree. The open
question for M12 is whether self-play can take a net past the teacher it
was distilled from.

**Evidence.** [`studies/gen0.md`](../results/studies/gen0.md); ledger rows 47–50.

### It sees it coming six moves earlier

**The hook.** In gen0's wins, it knew it was winning (by two pawns or
more) a median of **6.5 moves** before the hand-written engine realised it
was losing. That happened in 98.5% of them. The old engine always realised
in the end.

**Under the hood.** Measured from both engines' own reported scores in
every recorded game. It is a lead in *recognition*, not in accuracy: the
two evaluations don't share a centipawn scale, so ±2 pawns isn't the same
confidence on both.

**Evidence.** [`studies/gen0.md`](../results/studies/gen0.md), "What the games look like"; `raw/g6-*-games.jsonl.gz`.

### Is the fast engine computing the same thing as the trainer?

**The hook.** The net is trained with precise decimals and played with
small whole numbers, for speed. They disagreed by about 10 centipawns, a
tenth of a pawn. Was that a bug, or just rounding? An independent
re-implementation of the whole-number arithmetic matched the engine
*exactly*, on 1000 of 1000 positions, on all three instruction sets the
engine supports. And the rounding error predicted on paper came out at
about 10 centipawns.

**Under the hood.** `nnue_parity_test` asks two questions (D36): engine vs
an integer reference, **exact**, which catches arithmetic and SIMD bugs;
engine vs fp32, within 15 cp mean / 60 cp max, which catches feature
layout and weight order, where mistakes cost hundreds of cp. Rounding the
output weights costs about SCALE/QB/√12·√(Σa⁴), roughly 10 cp. Both
detectors were proven by breaking the engine on purpose: swapped output
halves fail 999 of 1000 checks at 450 cp, and a wrong castling-rook square
fails on the first castle. gen0: exact on scalar, AVX2 and AVX-512; fp32
mean 10.36 cp.

**Evidence.** [`studies/nnue-groundwork.md`](../results/studies/nnue-groundwork.md), "Parity"; timeline "gen0 training run".

### The GPU was waiting for the CPU

**The hook.** The graphics card was busy only 30% of the time. The rest of
the time it waited for the processor to unpack chess positions for it.
Three helper processes doing the unpacking made training more than **3×
faster**.

**Under the hood.** Decoding the 32-byte records into feature indices ran
at ~220k pos/s single-threaded, against a GPU ceiling of 728k. DataLoader
workers took training from 210k to 666k pos/s. gen0's 200 epochs (20B
positions) then took 8 h 06 min of training. Elapsed time was 22 h 22 min,
with an unexplained overnight stop and a run killed by closing an empty
terminal window: a scheduled task that runs a console program opens it in
Windows Terminal, and closing that window kills it. Since then long runs go
under `conhost --headless`.

**Evidence.** timeline "Training throughput (G4)" and "gen0 training run".

---

## Self-play (M12)

### 1.5 million games against itself

**The hook.** To train its successor, gen0 plays itself, a lot. In the
first two hours: **185,802 games**, about 27 a second on 14 processor
threads, with every game a fresh, screened opening. White scored 51.0%.
One game in six was resigned early: the score had said one side was 12
pawns up for eight plies running. The target is 200 million positions.

**Under the hood.** 5,000 nodes per move. Every quiet position is kept (129
per game) and labelled with gen0's score and the game's result. gen1 is
trained on these blended with λ = 0.7, plus the 242M Lichess positions
(D44). Each thread streams whole games to its own shard as they end, so a
stop loses only the games in progress. The first stretch, on 2026-10-23,
ran 6,952 s to 23,996,881 positions, and was resumed on 2026-10-26. The
run survived the end of the session that launched it, because it runs
under Task Scheduler, not a terminal. In G8's 400k-position test, 7.6% of
boards were repeats, mostly late endgames reached by different games and
positions repeated within a game.

**Evidence.** timeline "gen0 self-play datagen (G8)" and "gen1 self-play datagen run (G9 launch)"; [`raw/g10-gen1-datagen.log`](../results/raw/g10-gen1-datagen.log).

**How it ended (G10, 2026-10-27).** The run finished at **200,002,118
positions from 1,548,969 games**: 16.3 hours of play spread over four
days and four starts, at 12.26M positions an hour. White won 451,390,
Black 422,382, and 675,197 (43.6%) were drawn. One game in six
(252,926) was resigned early. The archive of the full run is in
[`raw/g10-gen1-datagen.log`](../results/raw/g10-gen1-datagen.log) and
`datasets.md`.

### A queen up, and it can't win

**The hook.** Watching gen0's self-play, the author said the endgames looked
"almost random". They were. Give gen0 a won ending against a bare king,
including king and queen against king (the first mate any chess player
learns), and at 5,000 nodes it won only 59 of the 223 the study replayed. In its own training data, **one position in seven**
turned out to be a lone king against a rook or a queen, and more than half
of those were labelled *draws*. Left as they were, they'd have taught the
next net that a queen up is a draw.

**Under the hood.** gen0 learned from Lichess positions, and humans resign
these endings, so in 242M positions a lone king against a rook or more
appears 1,236 times. gen0 rates a whole extra queen at +4.6 pawns and has no
pull toward the corner, so a depth-8 search finds nothing to improve and
shuffles until the fifty-move rule. Same positions, same search: Classic
converts 94%, gen0 26%, and ten times the nodes only takes gen0 to 52%. At
200M records the count was **29,650,845 (14.8%)**, 56.5% of them labelled
draws. The fix (D48) relabels them as wins for the stronger side and keeps
a random tenth: 2.96M records, still 2,400 times what Lichess had. It
can't fix the score half of the label: gen0's own scores there have a
median of +5.7 pawns and still no slope. Whether gen1 learns to *win* these
endings, and not only that it should, is something G11 can measure.
Repeated boards fell from 22.4% to 13.4% of the data, so these endings were
nearly half of all the duplication.

**Evidence.** [`studies/gen1-datagen-games.md`](../results/studies/gen1-datagen-games.md);
[`raw/g10-fix-lone-king.log`](../results/raw/g10-fix-lone-king.log),
[`raw/g10-lone-king-scores.log`](../results/raw/g10-lone-king-scores.log),
[`raw/g10-duplicates.log`](../results/raw/g10-duplicates.log),
[`raw/g10-duplicates-fixed.log`](../results/raw/g10-duplicates-fixed.log); D48;
`games.md`, games 83843, 69469 and 20735.

**Did it learn? (G11, 2026-10-28).** Mostly. The same 223 endings at the
same 5,000 nodes: gen1 wins **163** (73%), up from gen0's 59 (26%) and
past gen0 with ten times the thinking (115). It wins 107 that gen0 drew.
Classic still does better (209), and king and rook against king, the
hardest of these for a net with no feel for "drive the king to the edge",
is still only 19 of 35 (gen0 managed 1). The relabelled endings were 0.7% of
gen1's training records (2.96M of 411M). [log](../results/raw/g11-playout-gen1-5k.log).

**It knows it's winning, but not where to push (G12, 2026-10-29).** Ask
each engine to score king and rook against king with the lone king in the
corner, then one, two and three steps toward the centre. gen1 says 398,
404, 373, 403 centipawns: about four pawns up, wherever the king stands.
Classic says 659, 651, 605, 587: it is happier the closer the lone king
is to the corner, and that slope is what lets a shallow search find the
mate. With a queen it's the same: gen1 587–617 with no pattern, Classic
1096 down to 1038. gen0 had neither the size (+1.4 to +2.8) nor the
slope. So the relabelling taught gen1 *that* these endings are won, not
*how* to win them. This is a probe of eight positions, not a study.
gen1's own self-play still has far fewer of these endings: 4.2% of its
positions against gen0's 14.8%. [log](../results/raw/g12-lone-king-slope.log);
D49 has what comes next.

### It would rather have a rook

**The hook.** When a pawn reaches the last rank you can choose any piece,
and you almost always take a queen. In 3,131 sampled self-play games gen0
**underpromoted 153 times**: 124 to a rook, 20 to a knight, 9 to a bishop.
Ask gen0 to evaluate each position both ways, and in **106 of the 124 rook
cases it prefers the rook to the queen**, by a median of 1.6 pawns. The
handcrafted engine, given the same positions, prefers the queen every
single time, by 4.6 pawns.

**Under the hood.** Each underpromotion in the samples was played both
ways (`=Q` and the piece chosen), then given the engine's static `eval` and
a 5,000-node search, both from the promoting side's view. gen0: rook minus
queen, median +158 cp; knight minus queen, median −62 cp; bishop minus
queen, median +271 cp (8 of 9 prefer the bishop). Classic: queen ahead in
153 of 153 cases, by medians of 455 (vs rook), 785 (vs knight) and 722 cp
(vs bishop). The control rules out a sign error in the probe. Why gen0 does
this is not known. A guess, not tested: Lichess's quiet filter removes
every position whose best move is a capture, so a newly promoted queen
that is about to be taken, or about to take, rarely appears in gen0's
training data, and the net extrapolates. Most of these promotions came in
games the promoting side went on to win (106 of 153). So it's an
inefficiency more than a blunder. G11 can rerun the same probe on gen1.

**Evidence.** [`raw/g10-promotion-probe.py`](../results/raw/g10-promotion-probe.py),
[gen0 log](../results/raw/g10-promotion-probe.log),
[Classic log](../results/raw/g10-promotion-probe-classic.log),
[`raw/g10-underpromotions.log`](../results/raw/g10-underpromotions.log);
`games.md`, game 83843.

**What gen1 thinks (G11, 2026-10-28).** On the same 124 rook cases, gen1
prefers the queen in 106, by a median of 1.3 pawns, and the rook in only
18. It prefers the queen to a knight in 19 of 20 and to a bishop in 7 of 9.
In real games the habit mostly went too. Against Classic at 20,000 nodes,
gen1 underpromoted 11 of its 537 promotions (2.0%); gen0, in the same
match a week earlier, 30 of 443 (6.8%). One of gen1's few underpromotions
is a knight that mates (`games.md`, game 319). Why it changed is a guess,
untested: gen1's self-play data contains promotions and the captures that
follow them, which the Lichess quiet filter had removed.
[gen1 probe log](../results/raw/g11-promotion-probe-gen1.log),
[`raw/g11-promotions.log`](../results/raw/g11-promotions.log). The clip
`g11-promotion-probe-held` shows both nets' verdicts one above the other.

### The child beats the parent

**The hook.** gen1 learned from 1.5 million games gen0 played against
itself, plus the same human-game positions gen0 learned from. Then they
played. A statistical test that stops as soon as it is sure was sure after
**490 games**: gen1 is about **100 Elo stronger** than its parent: it scored
64.8% against it, winning 222 games and losing 77. At equal thinking time, 50 ms a move, it's +94 over 1000
games, and against the hand-tuned engine gen1 scores 94.6%, where gen0
scored 88%.

**Under the hood.** Same architecture (768→512×2→1), same search, same
binary; only the weights differ. gen1 was trained from scratch for 200
epochs (8 h 23 min on a laptop RTX 4060, 682k positions a second, 0.43 kWh
at the GPU board) on 242M Lichess positions and 173M self-play positions,
with self-play targets blended 70% score, 30% game result (λ 0.7). The loss
curve looks like gen0's: the train loss is flat from epoch 25, and the
validation loss falls mostly in the last third, as the learning rate decays
(0.0080 at epoch 50, 0.0074 at 200). The SPRT [0, 5]: +106.0 ± 24.5, LLR
+2.95, 245 pairs, pentanomial LL 4 / WW 50. The 50 ms match: +93.6 ± 16.2.
vs Classic: +497.4 ± 43.2 (gen0 +347.8 ± 30.0), and the chain gen0 + gen1
= +454 sits inside that interval. Elo by generation so far: Classic → gen0
+348, gen0 → gen1 +106.

**Evidence.** ledger rows 52–54; [`studies/gen1.md`](../results/studies/gen1.md);
timeline "gen1 training run, whole (G11)"; clips `g11-sprt-live`,
`g11-classic-live`, `gen1-train-timelapse`.

### The child plays itself

**The hook.** gen1, the net that beat its parent, spent 18 hours playing
itself to make the lessons for gen2: **1.94 million games**. Its games
look different from gen0's. They're a fifth shorter. Fewer are drawn
(35.6% against 43.6%). Twice as many end early because both sides agree
one of them is winning (30% against 16%). Half as many end with someone a
rook up and shuffling until the fifty-move rule. And the endings that
embarrassed gen0, a bare king against a rook or a queen, fell from one
position in seven to one in twenty-four.

**Under the hood.** Same binary, same 5,000 nodes a move, same opening
screen; only the net changed (gen0 → gen1). 200,001,546 positions,
103.1 per game (gen0: 129.1), W 638,406 / D 690,893 / B 611,412, 585,993
adjudicated. In the 1-in-500 sampled games (3,897 against gen0's 3,131):
fifty-move draws 6.2% (12.4%), ply-cap draws 0.7% (3.7%), checkmates
35.3% (41.0%). Fewer games reach mate because more are resigned first:
gen1 scores a won position higher, so the 1200 cp resign rule fires sooner.
Repeated boards fell from 22.4% to 11.8% of the data. One thing got
worse: it writes about 10% fewer positions an hour (11.07M against
12.26M). Why is not measured. The run also survived a pause: the author
stopped it overnight at 191.8M and it resumed with only the missing
positions, because every shard holds whole games.

**Evidence.** `datasets.md`, "gen1 self-play, for NNUE gen2"; timeline "gen2 self-play datagen run";
[`raw/g12-gen2-datagen.log`](../results/raw/g12-gen2-datagen.log),
[`raw/g12-fix-lone-king.log`](../results/raw/g12-fix-lone-king.log),
[`raw/g12-duplicates.log`](../results/raw/g12-duplicates.log),
[`raw/g12-find-stories.md`](../results/raw/g12-find-stories.md); `games.md`, game 442256.

### The grandchild barely beats the child

**The hook.** gen1 beat its parent by about 100 Elo, so gen2, trained on
gen1's games the same way, should be another big step. It wasn't. The
test that stops when it is sure took **four times as many games** (1,980
against 490) to decide gen2 is better at all, and settled on about **+24
Elo**. With equal thinking time (50 ms a move, 1,000 games) the gap was
+11 ± 16, too small to tell from nothing. Each lap of the self-play loop
now buys a quarter of what the last one did.

**Under the hood.** One change from gen1 to gen2 (D49): the self-play half
of the data came from gen1 instead of gen0. Same shape, same 200 epochs,
same λ 0.7, same 5,000 nodes per datagen move. SPRT [0, 5]: +24.4 ± 11.9,
LLR +2.95 after 990 pairs, pentanomial LL 75 / WW 129 (gen1's was LL 4 /
WW 50). At 50 ms: +10.8 ± 15.8. It isn't speed: same depth at 50 ms (13.9
against 13.6). The gap is larger at 20k nodes (mean depth 11.5) than at
50 ms (13.9), as if search covers part of what the better eval adds; the
intervals overlap, so that's a reading, not a finding. Against the
handcrafted engine gen2 still gains: +545 ± 50 (gen1 +497). Elo by
generation: Classic → gen0 +348, → gen1 +106, → gen2 +24.

**Evidence.** ledger rows 56–58; [`studies/gen2.md`](../results/studies/gen2.md);
clips `g13-sprt-live` (the LLR crawling to its bound), `g13-movetime-live`,
`gen2-train-timelapse`.

### Learning to push the king into the corner

**The hook.** With a rook and king against a lone king, you win by herding
the enemy king to the edge, then the corner. Two generations ago the net
couldn't do it: gen0 won 4 of 65 such endings. gen1 knew the position was
"won" but its evaluation was flat, the same score wherever the lone king
stood, so it often shuffled. gen2 converts **all 65**, at a budget where
even the handcrafted engine misses two, and its evaluation now *rises* as
the lone king nears the corner. Nobody wrote that rule into it. The only
thing it saw was its parent's games.

**Under the hood.** The 223 lone-king starts from gen0's self-play, played
out with one engine on both sides: gen0 5k won 59, gen1 5k 163, **gen2 5k
203** (KR vs K 65/65; Classic 5k 209 with 63/65), gen2 at 100k 216. Static
eval of K+R vs K with the lone king walking corner → centre: gen1 398 /
404 / 373 / 403 cp; **gen2 764 / 696 / 560 / 579**; Classic 659 / 651 / 605
/ 587. K+Q vs K: gen2 1089 → 852. The labels never changed (D48 relabels
these as wins and keeps a tenth, for gen1 and gen2 alike). What changed is
whose games they came from. A guess at the mechanism: gen1 won many of
these endings (163/223 at 5k), so its games contain the drive to the edge
with a known result at the end. gen0's games mostly contained the
shuffle.

**Evidence.** [`raw/g13-playout-classes.log`](../results/raw/g13-playout-classes.log),
[`raw/g13-lone-king-slope.log`](../results/raw/g13-lone-king-slope.log),
[`raw/g12-lone-king-slope.log`](../results/raw/g12-lone-king-slope.log);
`studies/gen2.md`, "Won endings".

## Meeting Stockfish (G13)

### The impostor

**The hook.** The first time the neural-net engine met Stockfish, it lost
36 games out of 40 to Stockfish's 3190 setting and did no better against
3100. That was alarming: in our own matches the net beats the handcrafted
engine 96% of the time, yet here it scored *worse* than the handcrafted one
had a few minutes earlier. It wasn't the net. An instruction sent in the
wrong order meant the "neural net" had quietly been the handcrafted engine
all along, playing under the net's name. With the instructions in the
right order and the same openings, the real net scored **46% against 3190**
instead of 7.5%.

**Under the hood.** The engine has two options, `EvalFile` (load a net)
and `EvalMode` (Classic or NNUE). It refuses `EvalMode NNUE` while no net
is loaded, prints `info string EvalMode NNUE needs a net; set EvalFile
first`, and stays on Classic. The anchor script, written in G12 and smoke
tested on Classic only, sent the mode first. The net then loaded fine, so
nothing failed, and nothing in the match log showed it. The tell was a
number that made no sense: "NN" 7.5% vs SF 3100 where Classic had 12.5%.
A three-line probe confirmed it: the same position, −23 cp with the mode
first (Classic's exact number), −6 cp with the file first. Fix: the file
goes first, and the script now asks the engine before any game whether it
really evaluates with the net, and stops if not. Seven minutes of compute
lost, and three matches kept as an accidental control: Classic and gen2 on
the same 80 openings against the same Stockfish settings (7.5% / 7.5%
against 46.2% / 56.2%). The engine's refusal was right; the silence was
the problem: a refused option leaves only an `info string` that the
harness doesn't read.

Epilogue (G14, the next day): the harness reads it now. Every option is
sent with its own `isready`, and any reply that isn't a known
acknowledgement stops the run before the first move (exit 3); `EvalMode`
must also be confirmed by the engine's `info string eval NNUE net …`. Run
with G13's wrong order, `run_sprt.py` now stops before any game and prints
the engine's refusal. Writing the test for it turned up a second, older bug:
an SPRT that stops early took two minutes to exit (62 s in the test, with
8 workers), because workers finishing their last pair couldn't exit while
their results sat unread. Now 4.3 s.

**Evidence.** [`raw/g13-option-order.log`](../results/raw/g13-option-order.log)
([script](../results/raw/g13-option-order.sh)); ledger rows 63–64 and 67–69;
clip `g13-scout-nn-sf3190` (the impostor) and `g13-scout-gen2-sf3190` (the
real one). The fix: commit `ad09b4f`, tests `OptionTest` and `StopTest` in
`testing/test_harness.py`, run log [`raw/g14-test-harness.log`](../results/raw/g14-test-harness.log).

### 3200: the first real number

**The hook.** For three weeks every strength number in this project was a
comparison with an earlier version of itself: +457 here, +348 there. On
30 October both engines played 600 games against Stockfish, the strongest
chess program there is, turned down to fixed strength levels that are
calibrated to a public rating list (CCRL Blitz). The neural-net engine
came out at **about 3200**, beating the 3006 setting three games out of
four and splitting evenly with 3190, the strongest setting there is. The
handcrafted engine came out at **about 2800**. (CCRL's ratings come from
engine-against-engine games, so they don't convert to a human's FIDE
rating.)

**Under the hood.** Stockfish 19 with `UCI_LimitStrength`: its source says
`UCI_Elo` 1320–3190 approximates CCRL Blitz, calibrated through the Stash
engine to within ±100. So every number here carries **±100 of shared,
systematic error** that more games can't remove, plus the statistical
interval (±28 for gen2, ±41 for Classic from 300 games each). At 60 s +
0.6 s, one thread: gen2 76.0% vs 3006 (→ 3206) and 50.7% vs 3190 (→ 3195);
Classic 75.7% vs 2625 (→ 2822) and 30.7% vs 2925 (→ 2783). A limited
Stockfish's strength barely depends on time, ours does, so the faster
scout (10 s + 0.1 s) rated both lower (3156, 2775). The two engines are
398 apart here, against +545 when they play each other directly, so our
own head-to-head numbers overstate the gap by about 150 (one data point,
different conditions). 0 illegal moves, crashes or time forfeits in 920
valid games. One caution about the comparison: CCRL's "Blitz" is 2 min +
1 s on its reference machine; this was 1 min + 0.6 s on a laptop, which
under-rates Horizon, if anything.

**Evidence.** ledger rows 59–66 and 70–73; [`studies/rating-anchor.md`](../results/studies/rating-anchor.md);
replay page [`rating-anchor-replays.html`](../results/studies/rating-anchor-replays.html);
clips `g13-scout-gen2-sf3190`, `g13-anchor-nn-live`.

### The queen that wanted to die

**The hook.** A lost position has one last trick: get rid of every piece
you can move, so the opponent's capture leaves you with no legal move at
all. That's stalemate, and stalemate is a draw. Against gen2, Stockfish
saved three games gen2 was winning this way, out of 300. The best one is game 63:
gen2 is a queen and a rook up and has just won Black's last rook. Black's
queen then throws itself at White's king, check after check, until
capturing it is the only sensible reply, and capturing it is stalemate.

**Under the hood.** Game 63 of gen2 vs Stockfish UCI_Elo 3006, 60 s +
0.6 s. 66.Kd5 Qd8+ 67.Ke4 Re6+ 68.Qxe6 (gen2: +8.19) Qd3+ 69.Kf4
(gen2: 0.00) Qg3+ 70.Kxg3, stalemate: Black's king on h8 and pawn on h6
(blocked by h5) can't move. Stockfish's own score had been 0.00 since
move 61. gen2's swung between +9.4 and 0.00 while its king walked from a3
to e4 across a board with Black's queen and rook still on it; it reached
0.00 only after the queen's first check, at 69.Kf4. From there, the queen
keeps checking whether it is taken or not, so the draw had become
unavoidable. The same trick with a rook, the "mad rook" that checks until
it is taken: game 45 (gen2's score fell from +4.50 to 0.00 in two moves)
and, at 3190, game 91 (+1.70 to 0.00). The anchor had six stalemates in
all: in games 11 and 30 the mad rook ended endings gen2 already scored as
drawn (0.00 for many moves), and game 110 was a drawn pawn ending.

**Evidence.** [`raw/g13-anchor-nn-sf3006-60_0.6.jsonl.gz`](../results/raw/g13-anchor-nn-sf3006-60_0.6.jsonl.gz),
games 11, 45, 63, 110; [`raw/g13-anchor-nn-sf3190-60_0.6.jsonl.gz`](../results/raw/g13-anchor-nn-sf3190-60_0.6.jsonl.gz),
games 30, 91 (printed with [`raw/g13-print-game.py`](../results/raw/g13-print-game.py)).

### Knowing when to stop

**The hook.** With a rating in hand, the obvious move was to keep going:
a bigger network, another generation of self-play. The numbers said the
next step would be small. Each lap of self-play had bought a quarter of
the one before (+106, then +24), and a bigger net might add some thirty
points, a gain smaller than the error in the rating itself. So the
project stopped training at 3200 and spent its last days on explaining
what it had built.

**Under the hood.** The choice was made on a written comparison (D51):
measured, gen2 about 3198 ± 28 (± ~100 calibration) and the self-play
curve +106 → +24 → +11 ± 16 at equal time; guessed and labelled as such,
the v1 net (1024 hidden, 8 output buckets) plus a third generation at
+15 to +60 over gen2 for about six to seven days of work, against two to
three days to the finished comparison and site. The deciding facts were
that the target (3000–3300) was already met and that a +30 gain can't be
seen through a ±100 calibration: it would show in an SPRT against gen2
and nowhere a reader would look. Deferred, not dropped: the estimates are
in D51 for anyone who wants to measure them. The same day the author also
turned down a perfect endgame solver for the engines, to keep their play
their own (D52). It comes back on this site as an experiment that never
touches them.

**Evidence.** ledger rows 56–57 and 70–73; `docs/internal/DECISIONS.md`
D51 and D52 (internal); [`raw/g13-three-piece-count.log`](../results/raw/g13-three-piece-count.log).

## The final comparison (G14)

### Same speed, one move deeper, 541 points stronger

**The hook.** The two engines share everything except how they judge a
position: one uses rules a person wrote, the other a neural net. Given the
same time per move, the net wins 94 games in 100 and loses between 2 and 3
(+541 Elo).
The usual story says a
net pays for its judgement with speed: it thinks better but slower. Not
here. It looks at about as many positions per second as the handcrafted
engine and, because it knows which lines to skip, it sees one move further
ahead in the same time.

**Under the hood.** SPEC §10 asks the question three ways and puts the
NPS ratio beside every answer (ledger rows 74–80, 58). NPS on the bench:
Classic 3,697k, gen2 3,563k, **1.04×**; in games about 1.14×. But the
bench to depth 13 takes gen2 2.24M nodes and Classic 3.98M, so at 50 ms
gen2's median depth is 13 to Classic's 12. Equal time, on the final engine:
**+541.1 ± 47.7** at 50 ms a move, +552.1 ± 46.0 on a 10 s + 0.1 s clock
(rows 85–86; before the mate-stop fix +526.7 and +530.7). Equal nodes:
+521 / +545 / +545 at 5k / 20k / 100k, flat over a 20× range. Equal depth,
the diagnostic SPEC said would flatter the net, came out *lowest* (+431,
+489, +453 at depths 6, 8, 10): at a fixed depth the handcrafted engine
gets its bigger tree for free, 1.08–1.34× the time. The plan was written
expecting a net 3–10× slower per node, for which equal depth is generous;
with an incrementally updated net on AVX-512, the cost per node all but
vanished (G6) and the trade reversed. Why the net's tree is smaller is a
guess (its more accurate eval lets eval-driven pruning fire more often);
the node counts are measured. On the public scale the gap is smaller, 398
(3198 vs 2800), so direct play between siblings overstates it.

**Evidence.** [`studies/comparison.md`](../results/studies/comparison.md);
ledger rows 74–80; [`raw/g14-nps.log`](../results/raw/g14-nps.log),
[`raw/g14-side-stats.log`](../results/raw/g14-side-stats.log); replay page
[`comparison-replays.html`](../results/studies/comparison-replays.html);
clip `g14-movetime-live`.

### The opening that hands over the king

**The hook.** In 1000 games at equal time, the handcrafted engine's
quickest win took twelve moves, and the neural net had little say in it.
The opening book, the list of starting moves both engines must play,
had already marched the net's king out to g6. One natural-looking move
later, the handcrafted engine announced mate in seven and hunted the king
across the board to c4. The same twelve-move game happened again,
move for move, at a different node budget and at a fixed depth.

**Under the hood.** Game 820 of rows 74, 77 and 80 (identical move lists):
book `1.f4 d6 2.Kf2 f6 3.g3 Kf7 4.c3 Kg6`, then 5.e4 h6 (gen2 −1.30 at
depth 10) 6.f5+ (Classic: mate in 7, depth 8) Bxf5 7.exf5+ Kxf5 8.Qh5+ g5
9.Bh3+ Ke5 10.d4+ Kd5 11.Qf3+ Kc4 12.Na3#. On the clock (row 75), gen2
searched to depth 15, played 5...e5 instead, survived the opening and was
mated on move 92. At 5k nodes and depths 6 and 8, Classic played 5.d4 and
gen2 won. Three of Classic's 20 wins in row 74 came from book lines where
gen2's king had already walked; `balanced8` was screened by the M6
material-only engine, which doesn't mind a king on g6 (G13: 410 of the
3000 lines walk a king; regenerating the book is owed work).

**Evidence.** [`raw/g14-movetime-games.jsonl.gz`](../results/raw/g14-movetime-games.jsonl.gz)
game 820 (printed with [`raw/g13-print-game.py`](../results/raw/g13-print-game.py));
[`raw/g14-classic-wins.py`](../results/raw/g14-classic-wins.py); clip `g14-game-820`;
`games.md`, "G14".

## The road not taken (G16)

### The tablebase we didn't build

**The hook.** We decided the engines would never be handed the answers to
the simplest endgames, so that everything they play stays their own. Then we
built the answer key anyway, as a referee, locked outside the engines. It
took three seconds to solve every position of king and rook against king,
and of king and queen against king, working backwards from checkmate. Then
we held it up against a database made in Glasgow in 1994: 28,056 positions,
28,056 agreements, 32 years apart. And one fact that surprised us: with the
strong side to move, **there is not one drawn position** in either ending,
out of 320,000. If it's your move, you can always win.

**Under the hood.** `testing/tablebase/horizon_tablebase.cpp` has no rules
of its own: nodes are FENs that `Position` accepts or refuses, and edges come
from `generate<LEGAL>` and `do_move`. Retrograde analysis runs on that graph,
inverted, from the checkmates: 216 for the rook, 364 for the queen. 399,112
and 368,452 legal positions, longest mates 16 and 10 moves as known, 3.1 s on
one core (D52 had guessed "a few % of datagen compute"). Checks: a forward
proof through the engine (0 wrong of 767,564), the UCI KRK database row by
row, and Stockfish 19 as referee (queen 208/208 the same mate length; rook
181 the same, 19 longer because it stopped early, none shorter, which is
the only result that could have hurt). The graded engines, in one line:
from the hardest rook positions (mate in 16) at 5k nodes, gen0 mates 17 of
50, gen1 30, Classic 35, **gen2 all 50**; at 100k, gen2's moves are 81–89%
perfect, level with Classic, against about 11% for a random move.

**Evidence.** [`studies/road-not-taken.md`](../results/studies/road-not-taken.md);
[`raw/g16-solve.log`](../results/raw/g16-solve.log),
[`raw/g16-stockfish-referee.log`](../results/raw/g16-stockfish-referee.log),
[`raw/g16-grades.md`](../results/raw/g16-grades.md),
[`raw/g16-playouts.tar.gz`](../results/raw/g16-playouts.tar.gz); D52; clips
`g16-retrograde-solve`, `g16-flawless`, `g16-gen0-shuffle`, `g16-classic-hangs`.

### Worse than a random move

**The hook.** Ask an engine's evaluation alone which move to play, with no
searching at all. gen0, the first net, picks the perfect move in a rook
ending 7.5% of the time. A random move manages 10.8%. Its instinct was worse
than picking blind, and on the queen ending it had distance **backwards**,
liking positions further from mate. Two generations later gen2 picks the
perfect move 23.4% of the time, more than double chance, and better than
the handcrafted evaluation, whose king table was written to say that corners
are where kings lose. Nobody ever told the net how far away mate was.

**Under the hood.** Over all 175,168 won rook positions and 144,508 queen
ones, Spearman correlation between static eval and true moves to mate
(negative is right): rook gen0 −0.012, gen1 −0.390, gen2 −0.457, Classic
−0.551; queen gen0 **+0.200**, gen1 −0.209, gen2 −0.288, Classic −0.364.
One-ply perfect picks: rook 7.5 / 17.4 / 23.4 / 21.3%, queen 8.1 / 16.5 /
18.6 / 15.2%, random 10.8% and 10.6%. So Classic still ranks positions
better, while gen2 picks moves better. gen2's mean eval on the rook falls
almost in a straight line, about 720 cp at mate in 3 to 510 cp at mate in 16.
D48's labels are results plus the parent's scores, with no distance in them,
so the slope came through the games: each generation's search reached further
than its evaluation could see, and the next net learned from that. That
last step is a guess at the mechanism, and the slope is the measurement. It
extends the four-position probe in "Learning to push the king into the
corner" to every position there is.

**Evidence.** [`raw/g16-evalmap.log`](../results/raw/g16-evalmap.log);
`studies/road-not-taken.md`, "What the evaluation alone knows".

### The mate that wasn't

**The hook.** We built the referee to measure how the nets play easy
endings. It found something nobody was looking for. In real games the engine
announced "forced mate in 13", then "mate in 10", then "mate in 13", then
"mate in 10", shuffling its rook back and forth until the game was drawn by
repetition, while the answer key said it was winning all along. It wasn't
one game: **12 of 1000** on the 10 s + 0.1 s clock. Every test we'd run on
those endings had come back clean, because every one of them was run without
a clock, and this bug only lives on a clock. One line fixed it. Across both
matches, 20 games thrown away became none. From the very position in the clip,
the fixed engine mates in fourteen moves, with its announced distance counting
down the whole way.

**Under the hood.** `search.cpp:761` breaks out of iterative deepening on
any mate score when no `go depth` or `go nodes` was given: a won game saves
its time. `4e2d27f` had excused those two limits, so every playout, SPRT,
datagen game and bench skips the line. Under a clock, a hash hit from an
earlier search gives a mate score after one iteration, the engine stops at
depth 1, and depth 1 can't see a repetition; hash scores don't know the
game's history anyway. In game 56:1 of row 75 the claims read 29, 28, 27 ...
while the table's distance was 14, 13, 12. Across the archive: 32 timed draws
after a claimed mate, all repetitions; at fixed nodes 0 in 938 (100k) and 1 in
344 (SPRT, a move-limit game, unrelated); the rating anchor 0 in 227, so 3198
and 2800 stand. A patched
copy built outside the tree stops only when `VALUE_MATE - |score| <= depth`.
Row 81, the same match as row 74: draws after a claim **8 → 0** (1 in 256 by
chance), +526.7 ± 43.8 → +539.0 ± 45.7, inside the error bars. Bench stays
3977846, because bench is `go depth`: the fix is invisible to the project's
own fingerprint, which is how the bug hid.

The fix went in as `548f538`, with a test that has to spring the trap first:
a mate claimed at depth 1, too far off to have been seen. Rows 85 and 86 are
rows 74 and 75 on the fixed engine: draws after a claim **8 → 0** and **12 →
0**, shallow claims 10,598 → 1,874, every one of those left a mate in 1. The
20 lost games' twins (same opening, same colours) went 19 wins and a draw, the
draw with no claim in it. The Elo rose (+526.7 → +541.1, +530.7 → +552.1) but
inside the error bars, so the gain is not proven; the time the fix might cost
didn't show (0 forfeits, mean think 252 → 249 ms). The stop rule is visible in
the new logs: from the clip's position, claims of mate in 5, 4, 3, 2, 1 arrive
at depths 9, 7, 5, 3, 1, exactly the depth where the mate can first be seen.
The rating anchor was not re-run (the author's choice): 0 of its 227 claims were
drawn, so 3198 and 2800 stand, on the binary before the fix.

**Evidence.** [`raw/g16-mate-claims.log`](../results/raw/g16-mate-claims.log),
[`raw/g16-matestop.patch`](../results/raw/g16-matestop.patch),
[`raw/g16-matestop.log`](../results/raw/g16-matestop.log),
[`raw/g16-matestop-games.jsonl.gz`](../results/raw/g16-matestop-games.jsonl.gz),
[`raw/g14-clock-games.jsonl.gz`](../results/raw/g14-clock-games.jsonl.gz)
game 56:1; [`raw/g16b-mate-claims.log`](../results/raw/g16b-mate-claims.log),
[`raw/g16b-gates.log`](../results/raw/g16b-gates.log),
[`raw/g16b-clip-after.log`](../results/raw/g16b-clip-after.log); ledger 74, 75,
81, 85, 86; `studies/road-not-taken.md`, "The bug it found"; `games.md`, "G16";
clips `g16-mate-that-wasnt`, `g16b-mate-that-was`.

### The afternoon the laptop was unplugged

**The hook.** To prove the fix worked, we already had the perfect evidence: a
thousand games played by the exact same program, byte for byte, so there seemed
no need to play them again. Then a routine number looked wrong. Both engines
had been seeing most of a move less far ahead than usual, in the same time, for
no reason in the code. The computer's own battery log had the answer: someone
had unplugged the laptop. It had played the whole match on battery, with its
screen asleep. Nothing crashed and the result looked normal. The match was
quietly a slower one, and we had written "same conditions" beside it.

**Under the hood.** Row 81's games were about to replace row 74's, on the
argument that the patched copy and the fix are the same code (true: sha256
`3fd33e04…` for both). Pulling the depths for the comparison page gave a median
of 12 to row 74's 13, on both sides. On ordinary moves (first 30 plies, no mate
score) gen2's mean was 10.79 against 11.58, and Classic's 10.15 against 10.92.
The fix can't do that, since those moves never reach the changed line. Rows
82–84 ruled out the binary: stock, patched, stock, back to back, 11.54 / 11.52 /
11.52. `powercfg /batteryreport` then showed `ac=0` from 13:51 to 15:34 and
Modern Standby across the match, and slicing row 81 by time shows the mechanism:
11.2 for four minutes, then a step at about 15:20 to 10.5, where it stays.
That the battery caused the step is an inference from timing, not a separate
test. On mains, standby is harmless: row 86 sits at 16.4–16.6 through two
standby periods, slice for slice like row 75. The whole power history against
every timed match shows row 81 alone was affected, so the anchor is clean. The
re-run took ten minutes and moved the answer from +539.0 to +541.1. The number
barely cared, but the page no longer claims something untrue.

**Evidence.** [`raw/g16b-power-history.log`](../results/raw/g16b-power-history.log),
[`raw/g16b-depth-by-time.log`](../results/raw/g16b-depth-by-time.log),
[`raw/g16b-probe.log`](../results/raw/g16b-probe.log); ledger 81–85;
`studies/road-not-taken.md`, "The bug it found".

## The clock (G23)

### Twelve seconds, then the old answer

**The hook.** In the rated games against Stockfish, Horizon now and then sat
on one early move for twelve or fifteen seconds: a sixth of its whole
game's time on a single decision. You might guess it had found something
deep. It had. Halfway through that think it saw that its planned move was
worse than it looked, and found a better one. Then the clock ran out, and
it played the planned move anyway. It hadn't finished checking every
alternative, so it threw out everything it had learned and went with its
earlier opinion. Late in a game the same thing happened on most moves.
Changing one rule, "if you've already proved a move better, play it",
gained about 34 Elo, with not a millisecond more thinking.

**Under the hood.** Iterative deepening searches depth 1, 2, 3, …. A *soft*
budget (clock/30 + ¾ increment) decides between iterations whether to
start another. A *hard* one (clock/4) stops the search mid-iteration. An
iteration that changes its mind can cost 6–7× the last. In the replayed
position (Classic, game 89 of the anchor), depth 21 finished at 1.7 s, so
depth 22 started, refuted f1g2 and switched to d2d4. Then the hard limit
fired. The old rule discarded any unfinished iteration, so Horizon played
f1g2 after 8.3 s spent proving it wrong. The previous best move is always
searched first, so any later move that raises alpha has beaten it at the
new depth. The fix plays that move (D59, `c0d126a`). Bench doesn't move,
because a depth-limited search never aborts. The surprise is how much
this mattered late in games. With a 60 s + 0.6 s clock the engine's
reserve settles near 2.45 s, where the hard limit is only 1.17× the soft
one, and 62–74% of moves after the engine's 60th ended on it. So most late
moves were played from one depth shallower than the search had reached.
In 300 games, both builds used the same time to the second (28,919 s vs
28,918 s), and the fixed one scored +33.7 ± 21.9 (+88 =153 −59). That is
self-play, so against other engines expect less.

**Evidence.** [`raw/g23-repro-abort.log`](../results/raw/g23-repro-abort.log),
[`raw/g23-time-profile-anchor.log`](../results/raw/g23-time-profile-anchor.log),
[`raw/g23-time-profile-match.log`](../results/raw/g23-time-profile-match.log),
[`raw/g23-timed-games.jsonl.gz`](../results/raw/g23-timed-games.jsonl.gz);
ledger row 87; `studies/time-management.md`; clip `g23-timed-replay`.

## The test suites (G23)

### The pawn the net wouldn't take

**The hook.** Chess has old exam papers for engines: positions where one
move is right, written up by people who studied them for weeks. On the
famous tactical one, *Win at Chess*, our two engines are level. Each
solves 294–295 of 300 in five seconds. On a harder, more positional
paper, the neural net solves 65 of 111 and the handcrafted engine 26. Two
of its positions are titled "poisoned pawn": a free pawn you must not
take. The handcrafted engine takes it both times, sure it is ahead. The
net leaves it both times. Stockfish, asked as referee, says taking costs
about three pawns in one and five in the other, and its own choice is the
net's move.

**Under the hood.** `horizon epd` runs a suite at a fixed movetime, with a
fresh hash table for each position. It reads the suite's SAN the way the
project reads all SAN (D5): by spelling every legal move and comparing. On
WAC the two engines differ on 9–11 positions and neither leads. On ERET
the net solves 48 positions Classic doesn't, and Classic 9 that the net
doesn't, at 5 s. The gap is widest on development (7/7 against 1/7) and king
attacks (5/8 against 1/8), problems where the answer is a judgement about
the position. Search depth doesn't explain it. Classic at 5 s reaches
depth 23.1 and solves 26. The net at 1 s reaches depth 20.3 and solves 56. In ERET 028 Classic
plays Rxb7 at +1.66, and Stockfish answers Nf3+ and scores it −2.42. In ERET 092
it plays Qxg2 at −0.28, and Stockfish scores it −6.37 after Rag1 Qxf2+ Kc1, with
White's rooks on the g-file. Each time Classic counts a pawn it has won and
misses what it costs. A handcrafted evaluation counts material and named
features. The net learned from positions that went on to win or lose.

**Evidence.** Ledger rows 88–91; `studies/tactics-suites.md`;
[`raw/g23-poisoned-pawns.log`](../results/raw/g23-poisoned-pawns.log),
[`raw/g23-epd-compare-eret.log`](../results/raw/g23-epd-compare-eret.log),
[`raw/g23-epd-classic-eret-5000.log`](../results/raw/g23-epd-classic-eret-5000.log),
[`raw/g23-epd-nn-eret-5000.log`](../results/raw/g23-epd-nn-eret-5000.log).
