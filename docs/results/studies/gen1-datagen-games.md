# Study: why the gen1 datagen games look so weak

2026-10-26, G14. Watching the gen1 self-play games (`watch_match.py` on
`data/gen1-games.jsonl`), the user judged the play at "way less than 1000 or
even 800", with endgame moves that "almost look random". This page records
why. Two of the reasons are by design. The third is a real weakness of gen0,
and it has leaked into the gen1 data in bulk.

## Setup

- **The games:** the gen1 datagen run (timeline, "gen1 self-play datagen
  run"): `data/bin/g14_1176c5d`, gen0 (`781b23c9`) on both sides,
  `--nodes 5000`, 8–10 random opening plies screened to |score| ≤ 150 cp,
  adjudicated resign at 1200 cp held for 8 plies. One game in 500 is
  written to `data/gen1-games.jsonl`. The first 2,000 lines of that file
  (1,995 games, taken 2026-10-26 18:35) are archived as
  [`raw/g10-datagen-sample-games.jsonl.gz`](../raw/g10-datagen-sample-games.jsonl.gz),
  and every count below is from that snapshot.
- **Tools:** [`raw/g10-datagen-strength.py`](../raw/g10-datagen-strength.py)
  (tallies, [log](../raw/g10-datagen-strength.log)),
  [`raw/g10-datagen-depth.sh`](../raw/g10-datagen-depth.sh)
  ([log](../raw/g10-datagen-depth.log)),
  [`raw/g10-datagen-playout.py`](../raw/g10-datagen-playout.py) (logs
  `raw/g10-playout-*.log`), and
  [`raw/g10-bare-king-count.py`](../raw/g10-bare-king-count.py)
  ([log](../raw/g10-bare-king-count.log)). Everything ran beside the datagen
  until it stopped at 18:34.

## 1. It thinks for about 2 ms a move (by design)

Over all 337,830 moves in the sample, the depth reached at 5,000 nodes has a
**median of 8** (min 3). The mean is 9.94, inflated by trivial positions where
iterative deepening runs to its cap of 245. Against a long search:

| position | eval | 5,000 nodes | 1,000,000 nodes |
|---|---|---|---|
| 1.e4 e5 2.Nf3 Nc6 3.Bb5 a6 | gen0 | depth 7, +30, 2 ms | depth 16, +37 |
| K+R vs K (`8/5k2/8/3K4/8/8/4R3/8 w`) | gen0 | depth 8, **+222**, Kd4 | depth 23, mate in 9 |
| K+Q vs K (same, queen on e2) | gen0 | depth 7, **+464**, Kd4 | depth 27, mate in 5 |
| K+R vs K | Classic | depth 7, +672 | depth 24, mate in 8 |
| K+Q vs K | Classic | depth 6, +1173 | depth 27, mate in 5 |

Shallow self-play is the normal trade: many cheap games, whose labels are
averaged over hundreds of millions of positions. Strength is measured in
matches, not here.

## 2. The openings are random on purpose (by design)

The first 8–10 plies are random legal moves, kept only if the engine scores
the result within 150 cp: for example the first sampled game opens
1.b3 f6 2.h3 Na6 3.Na3 g6 4.d4 c5 5.Bh6 Qb6. The point is variety, so that
the net does not see the same few openings millions of times. 393,889
random openings had been rejected when the run stopped.

## 3. gen0 cannot win won endgames (a real weakness)

How the 1,995 sampled games ended:

| ending | games |
|---|---|
| checkmate | 816 |
| draw by repetition | 391 |
| adjudicated resign | 320 |
| **draw by fifty-move rule** | **246** |
| draw, insufficient material | 142 |
| **draw at the ply cap** | **75** |
| stalemate | 5 |

**223 of the 321 fifty-move and ply-cap draws (11.2% of all games) ended with
one side a rook or more ahead.** The material at the end, by count:
K+R vs K 65 (both colours), **K+Q vs K 52**, K+R+N vs K 26, K+R+B vs K 21,
K+R+P vs K 7, K+Q+N vs K 5, K+B+N vs K 4, and a few others. K+Q vs K is a
mate any club player finds. Only 3 of the 223 games ever showed a mate score.

**Is it the depth or the evaluation?** To separate the two, each of the 223
games was replayed from the position where its final fifty-move stretch
began (halfmove clock 0), the same engine playing both sides at a fixed node
count, until the engine's `status` reported a result:

| eval | nodes | won | fifty-move | insufficient material | repetition | stalemate |
|---|---|---|---|---|---|---|
| gen0 | 5,000 | **59 (26%)** | 147 | 13 | 3 | 1 |
| gen0 | 50,000 | 115 (52%) | 74 | 19 | 13 | 2 |
| Classic | 5,000 | **209 (94%)** | 11 | 1 | 0 | 2 |

Same search, same node count, same positions: **Classic converts 94%, gen0
26%**. Ten times the nodes only takes gen0 to 52%. "Insufficient material"
here means the winning side lost its pieces, which gen0 did in 13 (5k) and
19 (50k) of these positions. So the search depth is a small part of it. The
evaluation is the cause.

**Why the net is lost here.** Classic has no special mop-up code, but its
endgame king table rewards the centre and punishes the corner. That gives
even a depth-6 search a slope to climb: push the lone king to the edge, then
the mate is within reach. gen0 learned only from
`data/lichess.bin`, and in its 242,033,308 positions **a lone king against a
rook or more occurs 1,236 times (0.0005%)**. Humans resign long before these
endings. The net is extrapolating, and its scores show it: a whole extra
queen is +4.6 pawns, a rook +2.2, against Classic's +11.7 and +6.7. With no
slope toward the edge, a depth-8 search sees no progress anywhere, every
move scores alike, and the play looks random. That is what the user saw.

## 4. Why the run did not just stop these games

Adjudicated resign needs both sides to agree on 1200 cp or more for 8 plies.
gen0 scores these endings at a few hundred centipawns, so it never fires,
and the games run to the fifty-move rule or the ply cap. The positions are
also under the 1500 cp recording cap, so all of them are written.

## 5. What it did to the gen1 data

Counted over every gen1 shard at the 18:34 stop (132,257,481 records):

| set | records | ≤ 6 pieces | lone king vs ≥ a rook | their labels |
|---|---|---|---|---|
| `lichess.bin` (gen0's data) | 242,033,308 | 1.25% | 1,236 (0.0005%) | no result stored |
| `gen1/*.bin` | 132,257,481 | 36.1% | **22,328,518 (16.9%)** | **draw 12,488,528 (56%)**, white win 5,105,503, black win 4,734,487 |

**One gen1 record in six is a lone king against a rook or more, and more
than half of those carry a "draw" label** for an ending that is a forced
win. The trainer's target is 0.7 × search score + 0.3 × result (`--lam 0.7`),
so as the data stands, gen1 would be taught in part that these endings are
drawn. That would reinforce gen0's blind spot rather than fix it. Deciding
what to do about it (dropping or relabelling these records, ending such
games as wins, tablebases, a mop-up term in datagen) is G10's call. None of
it has been tested yet.

## What this does not say

- **No absolute rating.** Horizon has never played a rated opponent, so
  "under 800" can't be confirmed or refuted. The only numbers are relative:
  gen0 beats Classic by +347.8 ± 30.0 at 20k nodes (ledger row 47). The
  endgame failure is real, though, and it would make any player look weak.
- The middlegame at 5,000 nodes was not measured separately here.

## What G10 did about it (2026-10-27)

The run was resumed and finished at 200,002,118 records. At 200M the wider
count (two minors count too) is 33,840,224 (16.92%,
[log](../raw/g10-bare-king-count-200m.log)); with the rule narrowed to a
bare king against at least a rook or a queen it is **29,650,845 (14.8%)**,
56.5% labelled draw. The user chose to **relabel them as wins and keep a
tenth** (D48, `train/fix_lone_king.py`): 2,963,414 kept, 173,314,687 records
in `data/gen1-fixed/`, which gen1 trains on. Repeated boards fell from
22.4% to 13.4% ([before](../raw/g10-duplicates.log),
[after](../raw/g10-duplicates-fixed.log)). gen0's scores on the kept
records are still flat (median +570 cp, 2.5% exactly 0;
[log](../raw/g10-lone-king-scores.log)), so the score part of the target is
unchanged. G11 can test whether gen1 converts these endings by replaying
the 223 positions above with gen1 (`raw/g10-datagen-playout.py`).

A second oddity in the same samples: gen0's static eval prefers a newly
promoted rook to a queen in 106 of 124 cases, where Classic prefers the
queen in all of them (`docs/showcase/stories.md`, "It would rather have a
rook"; [probe](../raw/g10-promotion-probe.log),
[control](../raw/g10-promotion-probe-classic.log)).
