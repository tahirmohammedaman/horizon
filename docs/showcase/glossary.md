# Glossary

The words the site uses that a chess fan may not know, each in a sentence
or two (D57, R2: the author chose a glossary). The site defines a term
where it first appears in each chapter, as a margin note or, on a phone, a
note that opens from the word; the Method page lists them all.

Definitions only: nothing here is a new measurement. Where a definition
quotes a number, it is one the chapters already give, with its source
there. The wording follows the chapters' own where they explain a term.

Each entry is a `### ` heading (the term as the reader sees it), a
`match:` comment (the regular expression that finds it in a chapter, case
sensitive), and the definition.

### Elo
<!-- match: \bElo\b -->
A rating scale defined by results. A player 100 points stronger is
expected to score about 64%, 200 points about 76%, 400 points about 91%.
A gap between two engines says how they fare against each other, not how
strong either is in the world.

### Error bar
<!-- match: \berror bars?\b|\b95% interval\b -->
How far a measured number could plausibly be off, because a match is a
sample of games. On this site it is the 95% interval: +541 ± 48 means the
true gap most likely lies between +493 and +589.

### CCRL
<!-- match: \bCCRL\b -->
Computer Chess Rating Lists: a long-running list that rates engines by the
games they play against each other. Horizon's public ratings are on its
Blitz list, reached through Stockfish's calibrated strength setting. It is
a different scale from human ratings.

### Stockfish
<!-- match: \bStockfish\b -->
The strongest open-source chess engine. It plays two parts here: it scored
the Lichess positions the first net learned from, and, held to fixed
ratings, it was the yardstick for Horizon's public ratings.

### Evaluation
<!-- match: \bevaluation\b -->
An engine's judgement of a position as one number, counted in pawns: +1.5
means a pawn and a half better. HorizonClassic adds up rules a person
wrote; HorizonNN asks its neural net. The two engines differ only here.

### Node
<!-- match: \bnodes?\b -->
One position visited by the search. "20,000 nodes a move" means each engine
looks at 20,000 positions and then moves, whatever the clock says, so the
effort is the same on any computer.

### Depth
<!-- match: \bdepth\b -->
How far ahead the search looks, in half-moves (one player's move each).
Past that depth it keeps following captures, and checks for one ply more,
so it sees a little beyond its nominal horizon.

### Equal time
<!-- match: \bequal time\b -->
Both engines get the same thinking time: 50 milliseconds a move, or the
same clock. If one engine computes more slowly, that counts against it.
It is the fair way to compare two engines, and the one this site leads
with.

### NNUE
<!-- match: \bNNUE\b -->
"Efficiently updatable neural network": a small net built for chess
engines. When a piece moves, only a few of its inputs change, so the
engine updates the first layer instead of recomputing it, and the net
costs about as much per position as a handcrafted evaluation.

### gen0, gen1, gen2
<!-- match: \bgen[012]\b -->
HorizonNN's three nets, in order. gen0 learned from Lichess positions
scored by Stockfish; gen1 and gen2 each also learned from the previous
net's games against itself. gen2 is the final net.

### Self-play
<!-- match: \bself-play\b -->
An engine playing itself to make training data: each position is saved
with the engine's own score and the game's result, and the next net learns
from them.

### SPRT
<!-- match: \bSPRT\b -->
Sequential probability ratio test: a match that keeps a running score of
the evidence and stops as soon as it is strong enough to accept a change
or reject it. It answers "is it better?" in as few games as the evidence
allows; fixed-length matches measure by how much.

### Opening book
<!-- match: \bopening book\b -->
A list of short openings the engines play before they start thinking, so
that a match doesn't repeat one game. Each opening is played twice, each
engine taking White once.

### Perft
<!-- match: \bperft\b -->
Short for performance test: count every legal sequence of moves from a
position to a given depth and compare with the published total. One wrong
move anywhere changes the count, so it is the standard check of a move
generator.
