# Study: gen1, the first self-play generation (M12, part 1)

2026-10-28, G14. The question: does a net trained on its parent's self-play
games beat its parent? M12 asks this of every generation (an SPRT, D44). The
compute ran unattended overnight (`data/night-g11.sh`); G11 checked and
recorded it.

## Setup

- **Binary:** `data/bin/g14_1176c5d` for both sides (bench 13 = 3,977,846,
  unchanged since G3), so the search is identical and only the net differs.
- **gen1:** `nets/gen1/final.hnn` (sha256 `2dcc80dc…a156`, short hash
  `cca22cca`), the same 768→512×2→1 SCReLU shape as gen0, trained **from
  scratch** for 200 epochs on 242.0M Lichess positions plus 173.3M of gen0's
  self-play positions (`data/gen1-fixed/`: lone-king endings relabelled as
  wins and thinned to a tenth, D48), λ 0.7 on self-play rows (D44). 8 h
  23 min on the RTX 4060 (timeline, "gen1 training run, whole").
- **gen0:** `nets/gen0/final.hnn` (`08fe7d94…ac07`), the M11 net
  ([study](gen0.md)).
- **Parity:** gen1 is exact against the integer reference on scalar, AVX2
  and AVX-512 (Release, Debug, Sanitize), mean 7.73 cp and max 28.2 cp from
  fp32 (gen0: 10.36 / 36.53).
- **Matches:** `balanced8` openings in pairs with colours reversed, a referee
  engine checking every move, every game recorded.

## Results

| measurement | result | |
|---|---|---|
| SPRT [0, 5], 20k nodes, 14 workers, adjudicated (row 52) | **+106.0 ± 24.5 Elo**, 64.8%, accepted after **490 games** | M12 gate ✓ |
| 50 ms/move, 7 workers, 500 pairs (row 53) | **+93.6 ± 16.2 Elo**, 63.1%, +457 =349 −194 | headline (D12) |
| gen1 vs Classic, 20k nodes, 500 pairs (row 54) | **+497.4 ± 43.2 Elo**, 94.6%, +924 =44 −32 | gen0 had +347.8 |

0 illegal moves and 0 crashes in all 2,490 games.

The SPRT crossed +2.94 after 245 pairs (62 s of play); a difference this
large is far outside the [0, 5] bounds. The pentanomial has 4 LL against 50 WW: gen1 lost both
games of a pair 4 times and won both 50 times.

Equal time and equal nodes agree (+94 and +106, inside each other's
intervals), as they did for gen0: the two nets have the same shape, so they
search at the same speed.

**Against Classic**, gen1 adds about 150 Elo to gen0's +348. The chain gen0
→ gen1 (+106) gives +454, which is inside the direct measurement's
interval. Nearly every game ends in mate (956 of 1000).

## What changed between the two nets

Three things were measured on the same inputs for both nets.

**Won endings (D48's question).** The 223 lone-king endings from gen0's
self-play, replayed at 5,000 nodes: gen1 wins **163** (73%), gen0 59 (26%),
gen0 with ten times the nodes 115 (52%), Classic 209 (94%). So relabelling
those records as wins (and keeping a tenth) taught gen1 more than "this is
winning": it converts most of them. It isn't finished. KR vs K is still
the weakest class, at 19 of 35 (gen0: 1), and 53 of the 60 failures are
fifty-move draws, the shuffling G10 described. D48's next step, rescoring
these records with a Classic search to give the score a slope, remains open.

**The rook habit.** gen0's static eval preferred a newly promoted rook to a
queen in 106 of 124 cases from its own games. gen1, on the same positions,
prefers the queen in 106 and the rook in 18 (median +133 cp for the queen).
In play, gen1 underpromoted 2.0% of its promotions against Classic (11 of
537); gen0 6.8% in the same match in G6 (30 of 443). Not all of those are
mistakes: Classic underpromotes too (1–6% across G6 and G11), and a promotion that mates or
avoids stalemate can be the only good move (`games.md`, game 319 below).
Why gen0 had the habit and gen1 mostly hasn't is a guess, untested:
self-play includes positions where pieces are just promoted and captured,
which the Lichess quiet filter removes.

**Self-play.** gen1's own datagen (running for G12) is more decisive than
gen0's: 103 positions a game against 129, 35.6% draws against 43.6%, and
30% of games resigned by adjudication against 16% (timeline, "gen2
self-play datagen run").

## Games

`find_stories.py` on all three files: [`raw/g11-find-stories.md`](../raw/g11-find-stories.md).
Hand-checked write-ups are in `docs/showcase/games.md` (G11 section): gen1
replays gen0's 13-move win over Classic almost move for move, and mates
with a knight promotion where a queen wouldn't even give check. The replay
page, with the highlights of all three matches:
[`gen1-replays.html`](gen1-replays.html) (`testing/export_games.py`).

## Files

- [`raw/g11-sprt.log`](../raw/g11-sprt.log), [`raw/g11-movetime.log`](../raw/g11-movetime.log),
  [`raw/g11-classic.log`](../raw/g11-classic.log); games
  `raw/g11-{sprt,movetime,classic}-games.jsonl.gz`.
- [`raw/g11-parity.log`](../raw/g11-parity.log), [`raw/g11-dump-parity.log`](../raw/g11-dump-parity.log).
- [`raw/g11-playout-gen1-5k.log`](../raw/g11-playout-gen1-5k.log),
  [`raw/g11-promotion-probe-gen1.log`](../raw/g11-promotion-probe-gen1.log),
  [`raw/g11-promotions.log`](../raw/g11-promotions.log).
- [`raw/g11-gen1-train.log`](../raw/g11-gen1-train.log),
  [`raw/g11-summary.log`](../raw/g11-summary.log).
