# Games worth showing

Each game here was found by `testing/find_stories.py` or the replay-page
highlights, then **checked by hand** against the recorded moves and both
engines' own scores. Scores are each engine's view of its own position, in
pawns; ±100 is how the record shows a forced mate. "Game N" is the number
in its games file, which `export_games.py` and `watch_match.py` use too.

Files: `20k` = [`raw/g6-nodes-games.jsonl.gz`](../results/raw/g6-nodes-games.jsonl.gz)
(gen0 vs Classic, 20,000 nodes/move, ledger row 47); `50ms` =
[`raw/g6-movetime-games.jsonl.gz`](../results/raw/g6-movetime-games.jsonl.gz)
(50 ms/move, row 48); `gen1` = [`raw/g10-gen1-games.jsonl.gz`](../results/raw/g10-gen1-games.jsonl.gz),
gen0's self-play samples (all 3,131, archived 2026-10-27).
In `gen1`, game numbers restart at each datagen start, and 27 repeat; the
numbers below are all from the first start (seed 1792762961, the file's first 380 lines). The replay page
for rows 47–48 is [`studies/gen0-replays.html`](../results/studies/gen0-replays.html).

---

### Thirteen moves (20k, game 599): gen0 sacrifices on move five

gen0 (White) against Classic, from a random opening in which Black had
played ...f5 and ...Nh6.

`1.d3 f5 2.d4 b6 3.Na3 a5 4.Nb5 Nh6` (book) **5.Bxh6** gxh6 6.e4 Kf7
7.Qh5+ Kg8 8.Nf3 Nc6 9.d5 Nb4 **10.Ne5** Nd3+ 11.Bxd3 Qe8 12.Qxe8 a4
13.Qf7#

- **For the fan:** gen0 gives up a bishop for a knight on move five to
  tear open Black's king, and is sure of it straight away: it scores its
  own position at +3.1, and Classic agrees it is losing (−2.5). On move 10
  gen0 announces a forced mate. Classic's queen falls on move 12, but by
  then nothing would have saved it.
- **Under the hood:** the quickest win in either gen0 match. It also shows
  the screening problem: an unscreened random walk (...f5, ...b6, ...a5,
  ...Nh6) handed Black a position that was close to lost before the
  engines took over. The match book (`balanced8`, D28) keeps lines a
  depth-8 search scores within ±50 cp, but it was generated at M6 by the
  material-only engine, for which "level" means "nobody has hung a piece
  yet". Lines that are positionally lost still pass. Regenerating the book
  with the current evaluation is a cheap improvement.

### Mate by a knight promotion (20k, game 7)

gen0 (White) against Classic, 55 moves. The ending: gen0 has a rook, a
bishop and a pawn on f7. Classic's last rook sits on f8.

… 51.f7 Rf8 52.Re8 b5 53.Rxf8 b4 54.Rg8 b3 **55.f8=N#**

- **For the fan:** the pawn reaches the last rank and becomes a *knight*,
  not a queen, and it is checkmate. It's one of chess's rarest finishes,
  and gen0 played it unprompted.
- **Under the hood:** the engine has no special rule for underpromotion.
  It searches all four promotions like any other moves and plays the first
  mate it finds. A queen may have mated here too; that was not checked.
  59 of the 2000 games against Classic had an underpromotion by one side
  or the other, most of them to a rook. Why a rook each time (avoiding a
  stalemate, or just an equal choice) has not been checked.

### "I'm winning", then mated (50ms, game 446): Classic's king walk

Classic (White) against gen0, 15 moves, from another bad random opening
(`1.f3 g5 2.Nc3 f6 3.Nh3 Bg7 4.Na4 b6`).

5.Nc3 d5 6.d4 Bxh3 7.gxh3 e6 8.e4 Ne7 9.f4 O-O 10.fxg5 c5 11.gxf6 Ng6
**12.fxg7** Qh4+ 13.Kd2 Qf4+ 14.Ke2 Qf2+ 15.Kd3 **c4#**

- **For the fan:** White's pawn has eaten its way to g7, one step from
  becoming a queen, and Classic rates its position **+2.4**. gen0 sees a
  forced mate in that same instant. Four checks drive White's king up the
  board to d3, and a humble pawn push, ...c4, finishes it.
- **Under the hood:** gen0 reports mate at depth 9. Classic, on the same
  search, still scored the position as winning. That is a recognition gap
  of the kind measured in [gen0.md](../results/studies/gen0.md) ("gen0
  sees it coming"), at its most extreme. It's also a mate by a pawn move,
  which `find_stories.py` flags.

### Ten pawns down, and both engines agree Black wins (50ms, game 958)

Classic (White) against gen0, 81 moves. From move 26 to move 36 White is
10 to 14 pawns of material ahead: a rook, extra pieces, and a pawn on b7.

- **For the fan:** by the material count it should be over for Black. It
  is, but the other way round. gen0's queen and knight are hunting White's
  king, and gen0 scores the position at −6 for White.
  Classic, holding all that extra material, *agrees* it is losing (−3.6 to
  −4.5 by its own score). The material comes back piece by piece, and Black
  mates on move 81.
- **Under the hood:** found by the "believed sacrifice" detector: the
  winner stays three or more pawns down for at least four of its own moves
  while its own score says winning. Checked move by move. It is a good
  showcase for why engines don't just count material, and why a material
  heuristic is a poor proxy for who is winning.

### Mate with the most common first move in chess (50ms, game 299)

gen0 (White) against Classic, 43 moves. Queen, knight and pawns against
Black's king, out in the centre, and four pawns: … 42.Qc7 Kd5 **43.e4#**.

- **For the fan:** the e-pawn, which in most games moves on the very first
  move, hasn't moved all game. It moves at last on move 43, two squares, and
  it is checkmate.

### The biggest comeback (20k, game 119)

gen0 (White) against Classic, 63 moves. Classic's own score had it 5.2
pawns down at its worst. In a rook-and-knight endgame gen0's own score
drops from +2.5 on move 45 to −2.3 on move 46: it had missed something.
Classic gives up its rook to push the h-pawn through to a queen
(47...Rxg3 48.fxg3 h1=Q), and wins.

- **Under the hood:** one of only 78 games gen0 lost at 20k nodes, and the
  replay page's "biggest comeback" pick. A good illustration that a net
  much stronger on average still has blind spots, here a passed rook pawn.

---

## Self-play (gen1 data, gen0 against itself)

From all 3,131 sampled games (one in 500 played), archived as
[`raw/g10-gen1-games.jsonl.gz`](../results/raw/g10-gen1-games.jsonl.gz);
`find_stories.py` output in
[`raw/g10-find-stories.md`](../results/raw/g10-find-stories.md). These are
5,000-node games from random openings, so the openings are odd on purpose and
the endgames are weak; [the study](../results/studies/gen1-datagen-games.md)
explains why.

### A rook, a bishop and a knight against a lone king, and a draw (gen1, game 83843)

White has king, rook, bishop and a pawn on g7. Black has only a king.

… 107.g7 Kb5 **108.g8=N** Ka4 109.Rb6 Ka3 110.Bg6 Ka2 … (50 moves of
rook, bishop and knight against a bare king) … **157.Rb2??** Kxb2, and
K+B+N against K runs to the 400-ply cap: **½–½**.

- **For the fan:** a pawn that could have become a queen becomes a knight.
  White then has three pieces against a lone king for fifty moves and
  never finds a mate. Finally it puts its rook next to the enemy king,
  which takes it. Bishop and knight can still mate in theory, but it's one
  of the hardest mates in chess, and it doesn't happen.
- **Under the hood:** gen0's own score stays between +2.8 and +9.1 for all
  50 moves after the promotion, never a mate score. That is the flat
  lone-king evaluation the study found. It made gen0's self-play label
  forced wins as draws, and G10 relabelled those records (D48). Why a
  knight: probing the position (below, "a rook rather than a queen") gives
  gen0's static eval +5.44 after g8=N and +1.09 after g8=Q. A 5,000-node
  search from the position after g8=Q finds a forced mate. The rook was
  lost at a halfmove clock of 97, three plies before the fifty-move rule
  would have drawn anyway; the capture reset the clock, which is why the
  game reached the ply cap.
- [`raw/g10-gen1-games.jsonl.gz`](../results/raw/g10-gen1-games.jsonl.gz), game 83843;
  [`raw/g10-promotion-probe.log`](../results/raw/g10-promotion-probe.log).

### 140 moves to promote two pawns (gen1, game 69469)

From move 56, White has king and two connected pawns (g and h) against a
bare king. It plays **140 moves** before 196.g8=Q, and mates at move 198.

- **For the fan:** any club player wins this in about fifteen moves.
- **Under the hood:** ten pawn moves in 280 plies, with up to 77 halfmoves
  (38 moves) of king shuffling between them. The fifty-move rule never
  quite caught it. The game is a win in the data, but most of its records
  are positions where the search saw no progress.
- [`raw/g10-gen1-games.jsonl.gz`](../results/raw/g10-gen1-games.jsonl.gz), game 69469.

### Two queens, and a draw (gen1, game 20735)

Black promotes twice, 77...g1=Q and 90...c1=Q, and the game is drawn at
the ply cap after 205 moves.

- **For the fan:** it sounds like a disaster, but both promotions were
  sound. The g-pawn was lost anyway, so it promoted and was taken (78.Kxg1).
  The c-pawn promoted, White's knight took it, and the bishop took the
  knight: a pawn for a knight. The real failure came later. From move 158
  Black had king, bishop and pawn against a bare king, and in 47 moves it
  did not win.
- **Under the hood:** another lone-king ending at depth 8, scored at about
  +2.3 for Black throughout. It's a ply-cap draw, so its records were draw
  labels before the G10 fix.
- [`raw/g10-gen1-games.jsonl.gz`](../results/raw/g10-gen1-games.jsonl.gz), game 20735.

Also checked, not written up:

- **Game 35097**, the "believed sacrifice": the finder's nine pawns was
  counted in the middle of a queen trade. The real deficit was four pawns
  for five moves (moves 14–17), while White's own score rose from +0.2 to
  +4.8; 17...Qxa3 18.bxa3 levelled the material, and White mated at move
  47. That's modest, and it came out of a random-opening mess.
- **Game 118574**, 57...h1=N: gen0 scores the knight (+2.74 static) a little
  below a queen (+3.44), and the search after each gives +2.18 and +1.67.
  So there's no clear reason in the record, and no story.

---

## gen1 against its parent and against Classic (G11, 2026-10-28)

Files: `sprt` = [`raw/g11-sprt-games.jsonl.gz`](../results/raw/g11-sprt-games.jsonl.gz)
(gen1 vs gen0, 20,000 nodes, adjudicated, ledger row 52); `g1-50ms` =
[`raw/g11-movetime-games.jsonl.gz`](../results/raw/g11-movetime-games.jsonl.gz)
(gen1 vs gen0, 50 ms/move, row 53); `g1-20k` =
[`raw/g11-classic-games.jsonl.gz`](../results/raw/g11-classic-games.jsonl.gz)
(gen1 vs Classic, row 54). `find_stories.py` output:
[`raw/g11-find-stories.md`](../results/raw/g11-find-stories.md). Replay
page: [`studies/gen1-replays.html`](../results/studies/gen1-replays.html).

### The same thirteen moves, one generation later (g1-20k, game 599)

The same opening as gen0's game 599 above, and the same opponent: gen1
(White) against Classic.

`1.d3 f5 2.d4 b6 3.Na3 a5 4.Nb5 Nh6` (book) **5.Bxh6** gxh6 6.e4 Kf7
7.Qh5+ Kg8 8.Nf3 Nc6 9.d5 Nb4 **10.Ne5** Nd3+ **11.cxd3** Qe8 12.Qxe8 a4
13.Qf7#

- **For the fan:** the child plays its parent's brilliancy. gen1 never saw
  gen0's game, and it was trained from scratch, but it finds the same
  bishop sacrifice on move five and the same mate on move thirteen. The
  only difference is on move 11, where gen1 takes the knight with a pawn
  and gen0 took it with the bishop. Either way it is mate in three.
- **Under the hood:** Classic is deterministic at fixed nodes, so the game
  repeats as long as White's choices do, and they match for ten moves. Both
  nets rate the sacrifice highly (gen1 +3.43 after 5.Bxh6, gen0 +3.10), and
  both report a forced mate from 10.Ne5. Classic still sees only −2.49 when
  it recaptures on h6.
- [`raw/g11-classic-games.jsonl.gz`](../results/raw/g11-classic-games.jsonl.gz), game 599;
  [`raw/g6-nodes-games.jsonl.gz`](../results/raw/g6-nodes-games.jsonl.gz), game 599.

### Mate with a new knight (g1-50ms, game 319)

gen1 (White) against gen0. After the rooks come off on move 66, White has
king and three pawns against a bare king.

… 70.e7 Kb8 71.e8=Q+ Kb7 72.c6+ Kb6 73.c7 Kb7 74.Qb8+ Ka6 75.Qa8+ Kb6
**76.c8=N#**

- **For the fan:** with a queen already on the board, gen1 promotes its
  second pawn to a *knight*, and it's checkmate. A second queen on c8 would
  not even be check. The knight checks from c8, and every square around
  the black king is covered: the queen covers the a-file and b7, the white
  king c5 to c7, and the a4 pawn b5.
- **Under the hood:** gen1's score had been a forced mate since 69.Kd6, at
  50 ms a move. This is the kind of
  underpromotion that's correct. gen0's habit was different: it chose
  rooks where a queen was simply better (stories, "It would rather have a
  rook"). In this match gen1 underpromoted 6 times in 448 promotions,
  gen0 12 in 241.
- [`raw/g11-movetime-games.jsonl.gz`](../results/raw/g11-movetime-games.jsonl.gz), game 319.

Also checked, not written up:

- **sprt, game 29**, the "collapse": gen0 (Black) reached +5.2 at
  46...Nf3 with a knight for two pawns, but gen1's own score agreed Black
  was better (about −3.3 to −5). gen0's score fell to +1.7 at 52...Ne1 and
  0 at 53...Nf3 as White's c-pawn ran. gen1 queened at move 66 and mated at
  move 81. It's a conversion failure by gen0, not a case of gen1 seeing
  something its parent missed.

---

## G12: gen1 plays itself (gen2's training data)

File: `gen2` = [`raw/g12-gen2-games.jsonl.gz`](../results/raw/g12-gen2-games.jsonl.gz),
3,897 sampled games of gen1 vs gen1 at 5,000 nodes a move (one in 500).
Game numbers restart at each datagen start; the numbers below are from
the first start (seed 1793138696). `find_stories.py` output:
[`raw/g12-find-stories.md`](../results/raw/g12-find-stories.md).

### A rook left hanging for eight moves (gen2, game 442256)

gen1 against gen1, from a random opening walk.

`1.e4 Na6 2.Na3 b5 3.f4 h6 4.Nf3 b4` (walk) 5.Nc4 Nc5 6.d3 e6 7.a3 bxa3
8.Rxa3 Nf6 9.e5 Nd5 10.Be2 Nb6 11.Nce3 d5 12.O-O a5 13.Nd4 Nb7
**14.f5** Bxa3 **15.Bh5** exf5 16.e6 O-O 17.Bxf7+ Rxf7 18.exf7+ Kxf7
19.Nexf5 Bxf5 20.Nxf5 Kg8 21.Nxh6+ gxh6 22.Qg4+ Kh8 23.bxa3 Qd7
24.Qh5 Qd6 25.Bxh6 Qe6 **26.Bf8+** Kg8 27.Qg5+ Qg6 28.Qxg6+ Kh8 29.Qg7#

- **For the fan:** 13...Nb7 opens the black bishop's diagonal onto the
  white rook on a3. White ignores it and pushes 14.f5. Black takes the rook,
  and White *still* doesn't take back. It throws everything at the king
  instead: a bishop on f7, knights on f5 and h6, the queen down the open
  g-file. It only bothers to win the bishop back on move 23. By then Black's
  king has nothing left around it. 26.Bf8+ is a discovered check: the
  bishop steps away and the queen on h5 checks down the h-file. Mate
  follows in three.
- **Under the hood:** White's own score never dips. It is +1.90 after
  14.f5, +2.06 after 15.Bh5, +5.02 after 22.Qg4+ and +8.89 after 25.Bxh6,
  then a forced mate in 4 from 26.Bf8+. At the low point (moves 15–22)
  White is 5 points of material down (1-3-3-5-9 count). **Checked deeper**
  (3–4M nodes, depth 18–19; [log](../results/raw/g12-game-442256-check.log)):
  gen1 still chooses 14.f5 (+2.28) and 15.Bh5 (+2.09). Classic, at the same
  depth, would play 14.Ra1 (+1.25) and recapture 15.bxa3 (+0.63). Neither
  engine finds a refutation, and both think White is better either way. So
  this is a style the net has, attack over material, not a proven
  brilliancy: Black's defence at 5,000 nodes was weak, and nothing here
  shows the attack would beat a strong defender.
- [`raw/g12-gen2-games.jsonl.gz`](../results/raw/g12-gen2-games.jsonl.gz), game 442256;
  clip `g12-game-442256`.

---

## G13: gen2 against gen1 (2026-10-30)

Files: `sprt` = [`raw/g13-sprt-games.jsonl.gz`](../results/raw/g13-sprt-games.jsonl.gz)
(gen2 vs gen1, 20,000 nodes, adjudicated, ledger row 56); `g2-50ms` =
[`raw/g13-movetime-games.jsonl.gz`](../results/raw/g13-movetime-games.jsonl.gz)
(row 57); `g2-20k` = [`raw/g13-classic-games.jsonl.gz`](../results/raw/g13-classic-games.jsonl.gz)
(gen2 vs Classic, row 58). `find_stories.py` output:
[`raw/g13-find-stories-sprt.md`](../results/raw/g13-find-stories-sprt.md),
[`raw/g13-find-stories-matches.md`](../results/raw/g13-find-stories-matches.md).
Moves printed with [`raw/g13-print-game.py`](../results/raw/g13-print-game.py)
(game numbers as `find_stories.py`'s, from 1); SAN written by hand from its
long algebraic, the results and checkmates as the referee engine ruled them.

### Exchange sacrifice, en passant, and mate by a pawn (sprt, game 859)

gen2 (White) against gen1, at 20,000 nodes a move.

`1.h4 h6 2.g3 e5 3.c4 a6 4.Rh2 c6` (book) 5.d4 e4 6.d5 Bb4+ 7.Bd2 Bc5
8.Bc3 Nf6 9.b4 Ba7 10.d6 a5 11.a3 e3 12.f4 Na6 13.Nf3 O-O 14.Bh3 Ne4
15.Qd3 Re8 16.Ng5 axb4 17.axb4 hxg5 18.hxg5 Qb6 **19.Rxa6** bxa6 20.Bg2 f5
**21.gxf6** (en passant) a5 22.Bxe4 axb4 **23.Bh7+** Kf7 24.Qg6+ Ke6
**25.f7#**

- **For the fan:** White lets a knight be taken on move 16 and gets only a
  pawn and an open h-file for it, then gives up a whole rook for a knight
  on move 19 to drag Black's pawn away from the defence. On move 21 it
  takes a pawn *en passant*, the rule where a pawn that jumps two squares
  can be captured as if it had moved one. That pawn finishes the game: on
  move 25 it steps forward to f7, and by stepping out of the way it lets
  the queen on g6 check the king along the sixth rank. Mate by a pawn move
  that doesn't itself give check.
- **Under the hood:** gen2's own score after 19.Rxa6 is +3.28 at depth 10,
  then +6.55 after 20.Bg2 and +10.70 after 22.Bxe4, and a forced mate in 3
  from 23.Bh7+. gen1 saw it late: −1.62 after 16...axb4, −3.30 after
  19...bxa6. One of the six mates by a pawn move in this SPRT.
- [`raw/g13-sprt-games.jsonl.gz`](../results/raw/g13-sprt-games.jsonl.gz), game 859.

### The same opening twice: a mate in ten, then a draw (sprt, games 1339–1340)

`balanced8` gives both engines the same eight book moves, once with each
colour: `1.a4 h6 2.b4 f6 3.Ra3 Kf7 4.d4 b6`. Black's king has already
walked to f7.

- **Game 1340, gen1 (White):** 5.d5 e5 **6.dxe6+** (en passant, with check)
  Kg6 7.Rg3+ Kh7 8.Qd3+ f5 9.Qxf5+ g6 **10.Qxg6#**.
- **Game 1339, gen2 (White):** 5.e3 e6 6.Rb3 Be7 7.Be2 f5 8.Nf3 d6 9.c4
  Nf6 10.O-O a5 11.b5 Nbd7 … a draw by repetition at move 37.
- **For the fan:** the opening book handed Black a king out for a walk.
  gen1 saw it at once: a pawn push, a capture *en passant* that gives
  check, and the king is hunted down the board to h7 and mated on move ten.
  gen2, the stronger net overall, played the same position calmly and only
  drew. Being better on average doesn't mean being better in every
  position.
- **Under the hood:** at 20k nodes, gen1 scored 5.d5 +1.39 (depth 8) and
  found mate in 4 after 6...Kg6; gen2 as White played 5.e3 at +1.07
  (depth 7) and never got the attack. gen2 as Black, after 6.dxe6+, saw −1.91 and
  walked into it. The opening itself is the other story: `balanced8` was
  screened at M6 by the material-only engine, so a king walk to f7 passes
  as balanced (regenerating it is owed work; see game 599 above).
- [`raw/g13-sprt-games.jsonl.gz`](../results/raw/g13-sprt-games.jsonl.gz), games 1339 and 1340.

## G14: gen2 against Classic, three ways (2026-10-30)

Files: `cmp-50ms` = [`raw/g14-movetime-games.jsonl.gz`](../results/raw/g14-movetime-games.jsonl.gz)
(equal time, ledger row 74); `cmp-5k` = [`raw/g14-nodes5k-games.jsonl.gz`](../results/raw/g14-nodes5k-games.jsonl.gz)
(row 76); the other five matches are `raw/g14-{clock,nodes100k,depth6,depth8,depth10}-games.jsonl.gz`
(rows 75, 77–80). `find_stories.py` output for all seven:
[`raw/g14-find-stories.md`](../results/raw/g14-find-stories.md). Replay
page: [`studies/comparison-replays.html`](../results/studies/comparison-replays.html).
Moves printed with [`raw/g13-print-game.py`](../results/raw/g13-print-game.py),
SAN written by hand from its long algebraic.

### The king the book walked out, mated in twelve (cmp-50ms, game 820)

Classic (White) against gen2. The book: `1.f4 d6 2.Kf2 f6 3.g3 Kf7 4.c3 Kg6`.

5.e4 h6 **6.f5+** Bxf5 7.exf5+ Kxf5 8.Qh5+ g5 9.Bh3+ Ke5 10.d4+ Kd5
11.Qf3+ Kc4 **12.Na3#**

- **For the fan:** both kings were sent for a walk by the opening book,
  but Black's went further, to g6. gen2 makes a quiet move, and the
  handcrafted engine sees a forced mate in seven at once: a pawn check,
  then queen, bishop, pawn and queen checks chase the king from g6 to c4,
  where a knight coming out from its home square finishes it. Every white
  move from move 6 to 11 is check.
- **Under the hood:** gen2 scored 5...h6 at −1.30 (depth 10), uneasy but
  not lost; Classic scored 6.f5+ as mate in 7 at depth 8, the check
  extensions carrying the search the extra plies. The identical 15 plies
  were played at 100k nodes (row 77) and at depth 10 (row 80). On the
  10 s + 0.1 s clock (row 75) gen2 reached depth 15, chose 5...e5, and
  lasted until move 92. At 5k nodes and depths 6 and 8, Classic played
  5.d4 and lost. Classic's quickest win in all three of rows 74, 77 and 80.
- [`raw/g14-movetime-games.jsonl.gz`](../results/raw/g14-movetime-games.jsonl.gz), game 820; clip `g14-game-820`.

### Fool's mate, eight moves in (cmp-5k, game 352)

Classic (White) against gen2, at 5,000 nodes a move. The book:
`1.h3 b6 2.f4 e6 3.b4 a5 4.Nf3 c6`.

5.bxa5 Be7 **6.axb6??** Bh4+ 7.Nxh4 Qxh4+ 8.g3 **Qxg3#**

- **For the fan:** the oldest trap in chess. White has pushed the f-pawn,
  so the diagonal from Black's queen to White's king is open. White grabs
  a second pawn; Black puts a bishop on h4 with check, gives it up, and the
  queen arrives on the same diagonal and mates on g3. gen2's quickest win
  of the 5k match: four moves after the book.
- **Under the hood:** Classic scored 6.axb6 +0.62 at depth 5, inside a
  5k-node budget; gen2 saw mate in 3 straight away (depth 12, 3 ms). A
  blunder of the small budget: at 50 ms and on the clock, Classic searched
  to median depths 12 and 16.
- [`raw/g14-nodes5k-games.jsonl.gz`](../results/raw/g14-nodes5k-games.jsonl.gz), game 352.

## G16: graded by the tablebase (2026-10-31)

### Mate in 16, not one move wasted (playout `hardest45`)

gen2 on both sides at 100k nodes, from the longest kind of rook ending there
is: White Ka8, Rb1; Black Ke4; White to move. Mate in 16.

1.Rb5 Kd4 2.Kb7 Kd3 3.Kc6 Ke4 4.Kd6 **Kf4?** 5.Re5 Kg4 6.Ke6 Kf4 7.Kf6 Kg3
8.Kf5 Kf3 9.Kg5 Kg3 10.Rf5 Kh3 11.Kf4 Kg2 12.Kg4 Kh2 13.Kf3 Kg1 14.Rh5 Kf1
**15.Rh1#**

- **For the fan:** the textbook method, played with no mistakes: bring the
  king up, use the rook as a fence, shrink the box, mate on the edge. Every
  white move keeps the fastest win. It took 15 and not 16 because Black made
  the one slip of the game.
- **Under the hood:** the table's distance after each white move runs 15, 14,
  13, 12, 10 ... 1, 0: all 15 perfect, 0 wasted; 4...Kf4 gives one move back.
  From the same position gen0 at 5k nodes draws by the fifty-move rule, and
  Classic at 5k, after wasting 72 moves, hangs the rook. Of the 50 hardest
  starts, gen2 at 100k mates all 50 but plays only this one flawlessly.
- [`raw/g16-playouts.tar.gz`](../results/raw/g16-playouts.tar.gz),
  [`raw/g16-games-lines.log`](../results/raw/g16-games-lines.log); clips
  `g16-flawless`, `g16-gen0-shuffle`, `g16-classic-hangs`.

### The mate that wasn't (cmp-clock, game 56:1)

Classic (White) against gen2 on the 10 s + 0.1 s clock. gen2 has king and rook
against king, won from the moment the last piece came off (mate in 15).

64.Ke5 Kg2 65.Kf5 Kf3 66.Ke5 Kg4 67.Ke4 Rh5 68.Ke3 Re5+ 69.Kd4 Kf4 70.Kd3 Re4
71.Kd2 Kf3 72.Kd3 Rg4 73.Kd2 Rd4+ 74.Kc2 Ke3 75.Kc3 Re4 76.Kb2 **Re5** 77.Kc1
**Re4** 78.Kb2 **Re5** 79.Kc1 **Re4** 80.Kb2, draw by threefold repetition.

- **For the fan:** the game's easiest ending, and the engine is telling
  everyone it has a forced mate. It does win this position; it just never
  plays the win. Its rook swings between e5 and e4 and the handcrafted engine,
  thoroughly lost, simply steps between b2 and c1 until the third repetition.
- **Under the hood:** from 66...Kg4 gen2 reports mate at every move: 29, 28,
  27, 26, 25, 22, 21, 14, 13, 9, then 13, 10, 13, 10. The table says the
  truth was 14 down to 6 at 76.Kb2, and each swing of the rook adds moves.
  From 67...Rh5 on, every reported depth is 1: a mate score from the hash
  table ends the search on a clock (`search.cpp:761`), and depth 1 can't see
  a repetition. Reported depths and claims are in the games file;
  the truth is in the log.
- [`raw/g14-clock-games.jsonl.gz`](../results/raw/g14-clock-games.jsonl.gz),
  pair 56 game 1; [`raw/g16-games-lines.log`](../results/raw/g16-games-lines.log);
  clip `g16-mate-that-wasnt`; `stories.md`, "The mate that wasn't".

### The same rook, after the fix (the position of cmp-clock 56:1)

Not a game from a match: the fixed engine (`g16b_548f538`) given the position
above, 8/8/7r/3K4/8/8/8/7k w, with gen2 holding the rook and Classic the king,
250 ms a move and a fresh hash. Mate in fourteen of gen2's moves. Its first move
wastes one; the referee marks every move after that perfect.

- **For the fan:** the same pieces on the same squares. This time the rook
  doesn't dither. The announced distance only ever falls, and the game ends in
  mate instead of a shrug.
- **Under the hood:** gen2's claims read 17, 15, 14, 13, 11, 10, 8, 6, 5, 4, 3,
  2, 1, against the table's 14 down to 1, so the claim is an upper bound that
  closes on the truth. The last five arrive at depths 9, 7, 5, 3, 1: the search
  stops as soon as it could have seen the mate itself. The warm hash of the real
  game isn't reproduced here, so this shows what the fixed engine does from
  that position, not what the old one would do from a cold start.
- [`raw/g16b-clip-after.py`](../results/raw/g16b-clip-after.py),
  [`raw/g16b-clip-after.log`](../results/raw/g16b-clip-after.log); clip
  `g16b-mate-that-was`. In the real re-run, pair 56 game 1 was won in the
  middlegame ([`raw/g16b-clock-games.jsonl.gz`](../results/raw/g16b-clock-games.jsonl.gz)).

## G23: the clock fix match (2026-12-04)

### Queen and be mated, so take a knight (g23 match, game 33)

gen2 against gen2 (`g23_3869e8e` White, `g16b_548f538` Black), 60 s + 0.6 s,
ledger row 87. By move 77 White has king and rook, and Black king and two
pawns: one on a7, and one on f4 running for f1, its king beside it.

- **For the fan:** after 79...f2 80.Rb2+ Ke1 81.Ke3, Black is one move from
  a new queen, and 81...f1=Q would be mate in one: 82.Rb1#. The black king
  on e1 has no square, and its own queen on f1 can't get between. So Black
  promotes to a **knight** instead, 81...f1=N+, which gives check. The knight
  then hops f1–g3–f1 under the white king's nose, and the game is drawn 81
  moves later as rook against knight.
- **Under the hood:** Black (the build without the clock fix) found 81...f1=N+
  at depth 33 in 616 ms, scoring −1.82 from its side: worse, but alive.
  Rook against knight is usually a draw, and the scores never got far enough
  for the adjudicator to award a win. The game was adjudicated a draw at
  move 162. The SAN and the mate after 81...f1=Q were checked with the engine's
  new `san` command (`san 2 f1=Q Rb1#`). The position before the promotion is
  `8/p7/8/8/8/4K3/1R3p2/4k3 b - - 3 81`.
- [`raw/g23-timed-games.jsonl.gz`](../results/raw/g23-timed-games.jsonl.gz),
  pair 16 game 0 (`testing/find_stories.py` lists it as game 33).
