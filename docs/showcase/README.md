# Horizon — the showcase

Raw material for the public docs site (M15, `docs/public/`). The site
should be a **learning showcase**, one that a chess fan with no interest in
code reads for fun and an ML or systems engineer reads for the technique.
This folder is where the stories and games are kept *as they happen*, so
the site is built from things that really occurred, not reconstructed
from memory at the end (D46).

| file | what is in it |
|---|---|
| [`stories.md`](stories.md) | the story bank: surprising results, bugs, failed ideas, discoveries, one entry each, in project order |
| [`games.md`](games.md) | games worth showing, verified by hand, with their move lists and where the full record lives |
| [`recordings.md`](recordings.md) | footage for the planned video: terminal recordings of real runs, their sources in [`recordings/`](recordings/) (D47) |

## How an entry is written

Every story has three layers, so either reader can stop after the one they
came for:

1. **The hook.** For the chess fan. What happened, in plain words, and why
   it is surprising, funny or beautiful. No jargon that is not explained
   in the same sentence.
2. **Under the hood.** For the technical reader. The mechanism, the
   numbers, what it teaches about engines, search, tuning or ML.
3. **Evidence.** Links to the ledger row, raw log, study or game file the
   story rests on. A story without evidence does not go in.

Honesty rules, the same as `docs/results/`: record only what was measured,
quote numbers exactly, and call a guess a guess. A good story told
truthfully beats a better one embellished.

## Keeping the material

- **Game files a story cites are never deleted.** Match games are written
  with `--games`; datagen samples with `--sample-games`. Copy each one into
  `docs/results/raw/` as `.jsonl.gz` when its phase closes.
- `testing/find_stories.py FILE...` lists the candidate moments in a games
  file: highlights, underpromotions, long sacrifices the winner believed in,
  collapses, mates by a pawn, a king or castling. **Check every candidate
  by hand before writing it up.** The detectors only point; they read
  material off FENs and cannot tell a sacrifice from a trade in progress
  without help.
- `testing/export_games.py` turns chosen games into a self-contained replay
  page, the obvious form for the site's game sections.
- **Footage for the video** (D47): record live runs with
  `testing/record_run.sh` (headless, real time, one house style; never a
  screen capture). Its `.cast.gz` source goes in `recordings/`, the `.mp4`
  outside git, and a row in `recordings.md`. See that page for what is
  worth recording.
- Pictures worth keeping as they happen: loss curves (`train/watch_train.py`
  draws them from the log), Elo by generation, the eval graph of a
  favourite game.

## A possible shape for the site

A draft, to be revised as the project grows:

1. **Two engines, one brain stem.** Why the same search with two
   evaluations makes a fair experiment (D3, D4).
2. **Teaching a program the rules.** Perft, and the bugs perft could not
   see.
3. **Thinking faster by thinking less.** Search, pruning, and the five
   tricks that are worth more together than apart.
4. **What a chess player knows.** Building the handcrafted evaluation one
   SPRT at a time, the king-safety disaster, the tuner that overfitted to a
   hundred positions.
5. **How do you know it's better?** Paired openings, the pentanomial, the
   SPRT, and the experiments that silently measured nothing.
6. **A net that learned from Stockfish's homework.** gen0: distillation,
   quantisation, parity, and +350 Elo nobody expected.
7. **Learning from itself.** Self-play generations, λ, and whether each net
   beats the last (M12).
8. **The comparison.** Classic against NN at equal time, nodes and depth
   (M15).
9. **The games.** The best of them, replayable.
