# Recordings

Footage for the planned YouTube video (D47), kept as it happens like the
stories and games. Every clip is a terminal recording of a real run, made
headless with `testing/record_run.sh` and drawn in one house style
(2560×1440, 30 fps, JetBrains Mono, a dark theme), never a capture of the
screen. So it runs in real time, can't be covered or locked out, and every
clip in the video matches.

- The **source** of each clip is its `.cast.gz` in
  [`recordings/`](recordings/): every byte the program wrote, and when. It
  is small and tracked, so a clip can be drawn again at any time:
  `testing/record_run.sh --render recordings/X.cast.gz OUT.mp4`.
- The **video** (`.mp4`) lives outside git, in `HORIZON_MEDIA_DIR`: on the
  G14, `<videos>/horizon/<date>-<name>/`.

## What to record

The moments that happen once, while they happen:

- a long run at full tilt: datagen or a match with every core busy
  (`htop`, the log below it);
- a live viewer: `testing/watch_match.py` on a match, SPRT or datagen
  sample, `train/watch_train.py` on a training log;
- a milestone result arriving: the SPRT line crossing its bound, the
  first net that beats the last one, a loss curve flattening;
- a bug on screen before its fix, when it can be shown safely.

Replays of finished files can be recorded later just the same, so a missed
live moment is not lost if its games file or log was kept:
`testing/watch_match.py` on an archived games file,
`train/watch_train.py --replay SECONDS LOG` for a time-lapse of a training
log, `train/watch_gpu.py --replay CSV` for recorded `nvidia-smi` samples.
A replay says so on screen and in its row here. Never mock data: footage
shows what happened.

For the GPU, start a sampler next to a training run and watch or record it:
`nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw --format=csv -l 1 > data/<run>-gpu.csv`,
then `train/watch_gpu.py data/<run>-gpu.csv`.

```bash
# in WSL / the toolbox, from the repo root; NAME, SECONDS, then the command
testing/record_run.sh --note "gen1 self-play, live" gen1-selfplay 180 -- \
    python3 testing/watch_match.py data/gen1-games.jsonl
testing/record_run.sh --below "tail -n 7 -f data/gen1-datagen.log" \
    --note "all 14 cores busy" gen1-htop 120 -- htop
```

`record_run.sh` appends a row below; replace "(describe me)" if no `--note`
was given.

## The clips

| Date | Name | Length | What's on screen | Command |
|---|---|---|---|---|
| 2026-10-26 | `gen1-selfplay-viewer` | 3:05 | gen1 datagen, live, 5h24m into its start: sampled gen0-vs-gen0 games move by move, the eval bar, the running tally (White +435 =640 Black +378), end reasons, latest results, storylines | `python3 testing/watch_match.py data/gen1-games.jsonl` |
| 2026-10-26 | `gen1-htop-datagen` | 2:06 | the same run: all 14 cores at ~100%, the 14 `datagen` workers (gen0 net, 5000 nodes), load ~15; below, the log at 12.36M positions/h | `htop`; below: `tail -n 7 -f data/gen1-datagen.log` |
| 2026-10-26 | `gen0-train-timelapse` | 2:37 | gen0 training (G5), time-lapse replay of the real log: 200 epochs, 8h06m of training on the RTX 4060 in 2.5 min; loss curves falling, ~690k pos/s, the stops and restarts as they happened | `python3 train/watch_train.py --replay 150 docs/results/raw/g5-gen0-train.log` |
| 2026-10-26 | `gen0-gpu-starved` | 1:16 | the GPU waiting for the CPU (G4), replay of real data: 52 s of nvidia-smi samples with no DataLoader workers (busy 0-53%, mean 29.7%, at 0% in 6 of 27 samples, 3 of them before training began), then the workers sweep: mean GPU busy 37% to 69%, 319k to 666k pos/s (2.1x) | `bash -c python3\ train/watch_gpu.py\ --replay\ docs/results/raw/g4-probe-gpu-before.csv\ \&\&\ python3\ train/watch_gpu.py\ --sweep\ docs/results/raw/g4-probe-workers.log\ --ceiling\ 728531` |
| 2026-10-27 | `gen1-train-live` | 2:25 | gen1 training, live, 11–14 min in (epochs 4→5 of 200 arrive): train/valid loss falling on Lichess + gen0 self-play (lone-king fix applied), 697k pos/s, mean of last 5 679k, ETA 8h19m on the RTX 4060 | `python3 train/watch_train.py data/gen1-train.log` |
| 2026-10-27 | `gen1-gpu-live` | 1:29 | the RTX 4060 during gen1 training, live (nvidia-smi every 5 s): 99% busy, mean 93.6% over 179 samples with none at 0%, 561 MiB, ~65 W. Compare `gen0-gpu-starved` | `python3 train/watch_gpu.py data/gen1-gpu.csv` |
| 2026-10-27 | `g10-fix-lone-king` | 1:48 | the lone-king fix (D48), re-run for the camera into a throwaway directory: 56 shards relabelled and thinned, 29,650,845 lone-king records found (56.5% labelled draw), 2,963,414 kept, 173,314,687 written, 109 s beside training (74 s alone). Output byte-identical to the real run (`raw/g10-fix-lone-king-rerun-compare.log`) | `train/.venv/Scripts/python.exe -u train/fix_lone_king.py data/gen1 data/scratch/gen1-fixed-rerun --keep 0.1 --seed 0` |
| 2026-10-27 | `g10-promotion-probe` | 0:05 | gen0 thinks a new rook beats a new queen: every underpromotion in the samples, promoted both ways and evaluated (top: gen0; below: Classic, the control). The real run takes 5 s: 153 cases scroll past and end on the summaries, gen0's rook ahead of its queen in 106 of 124 and Classic's queen ahead in all of them. Hold the last frame in the edit. Re-rendered 2026-10-28 with the fixed renderer (5.1 s; ends on the summaries, not tmux's exit) | `python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl; below: MODE=Classic python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl` |
| 2026-10-27 | `g10-game-83843` | 1:34 | game 83843 (gen1 samples, first start): 108.g8=N, fifty moves of R+B+N vs a lone king, 157.Rb2?? Kxb2, drawn at the ply cap | `python3 testing/watch_match.py --speed 5 data/g10-game-83843.jsonl` |
| 2026-10-28 | `g11-parity` | 0:00 | G11 gate: nnue_parity_test with the gen1 net, scalar vs SIMD, Release build (it also passed on Debug and Sanitize). The test runs in about 50 ms, so the clip is 0.1 s: the doctest banner, then the whole result (0 positions differ from the integer reference, mean 7.73 cp from fp32, 13/13 assertions, SUCCESS). Hold the last frame in the edit. The first render showed only the banner (a renderer bug, fixed and re-rendered from the same cast 2026-10-28; stories, "The film that lasted a tenth of a second") | `build/Release/tests/horizon_tests -tc=nnue_parity\* -s` |
| 2026-10-28 | `g11-sprt-live` | 3:59 | M12 gate SPRT, live: gen1 vs gen0, 20k nodes, 14 workers, adjudicated; LLR toward [0, 5]. The clip starts 20 s into the SPRT, and the last game ends about 42 s into the clip (LLR +2.95, accepted after 490 games, +106 Elo) | `python3 testing/watch_match.py data/g11-sprt.jsonl` |
| 2026-10-28 | `g11-classic-live` | 1:59 | gen1 vs HorizonClassic, live: the net against the handcrafted eval, 20k nodes, 14 workers | `python3 testing/watch_match.py data/g11-classic-games.jsonl` |
| 2026-10-28 | `g11-promotion-probe` | 0:02 | the underpromotion probe again, after the lone-king fix: every underpromotion in the gen1 samples, promoted both ways (top: gen1; below: gen0). Superseded by `g11-promotion-probe-held`: here gen1's pane closes when it finishes (1.9 s) and gen0's takes the whole screen, so the last frame shows only gen0's numbers. Re-rendered 2026-10-28 so it no longer ends on tmux's exit | `env NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl; below: NET=nets/gen0/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl` |
| 2026-10-28 | `gen1-train-timelapse` | 2:30 | gen1 training, time-lapse replay of the real log: 200 epochs on Lichess + gen0 self-play | `python3 train/watch_train.py --replay 150 data/gen1-train.log` |
| 2026-10-28 | `gen2-htop-datagen` | 2:00 | gen2 datagen, live, ten minutes in: gen1 plays itself on all 14 cores | `htop; below: tail -n 7 -f data/gen2-datagen.log` |
| 2026-10-28 | `g11-promotion-probe-held` | 0:20 | the underpromotion probe after the lone-king fix, re-recorded so both panes stay up: top gen1 (queen ahead: r median +133 cp, queen lower in 18 of 124), below gen0 (rook ahead in 106 of 124). Same command as g11-promotion-probe, whose gen1 pane closed at 1.9 s | `env NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl; below: NET=nets/gen0/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen1-games.jsonl` |
| 2026-10-29 | `gen2-train-live` | 2:25 | gen2 training, live, about 35 min in: epoch-by-epoch train/valid loss on Lichess + gen1 self-play, the RTX 4060 | `python3 train/watch_train.py data/gen2-train.log` |
| 2026-10-29 | `gen2-gpu-live` | 1:29 | the RTX 4060 during gen2 training, live (nvidia-smi every 5 s) | `python3 train/watch_gpu.py data/gen2-gpu.csv` |
| 2026-10-29 | `g12-game-442256` | 1:14 | game 442256 (gen2 samples, gen1 vs gen1): White leaves a rook hanging on a3 for eight moves and mates on move 29 | `python3 testing/watch_match.py --speed 2 data/g12-game-442256.jsonl` |
| 2026-10-30 | `gen2-train-timelapse` | 2:30 | gen2 training, time-lapse replay of the real log: 200 epochs on Lichess + gen1 self-play (7 h 53 min in 150 s) | `python3 train/watch_train.py --replay 150 data/gen2-train.log` |
| 2026-10-30 | `g13-parity` | 0:00 | G13 gate: nnue_parity_test with the gen2 net, scalar vs SIMD, Release build (it also passed on Debug and Sanitize). As with `g11-parity`, the test runs in a blink, so the clip is 0.1 s: the doctest banner, then the whole result (scalar, AVX2 and AVX-512 each 11.029 cp mean / 39.398 cp max from fp32, exact against the integer reference, 13/13 assertions, SUCCESS). Hold the last frame in the edit | `build/Release/tests/horizon_tests -tc=nnue_parity\* -s` |
| 2026-10-30 | `g13-sprt-live` | 4:00 | M12 gate SPRT, live: gen2 vs gen1, 20k nodes, 14 workers, adjudicated; LLR toward [0, 5] | `python3 testing/watch_match.py data/g13-sprt.jsonl` |
| 2026-10-30 | `g13-classic-live` | 2:00 | gen2 vs HorizonClassic, live: the third net against the handcrafted eval, 20k nodes, 14 workers | `python3 testing/watch_match.py data/g13-classic-games.jsonl` |
| 2026-10-30 | `g13-movetime-live` | 2:00 | the headline match, live: gen2 vs gen1 at 50 ms a move, 7 workers. Recorded cast-only while the timed games ran, drawn afterwards by `g13-gate.sh` (705 frames, 119.7 s). The match ended +10.8 ± 15.8: at equal time the third net is barely ahead of the second | `python3 testing/watch_match.py data/g13-movetime-games.jsonl` |
| 2026-10-30 | `g13-promotion-probe` | 0:05 | the underpromotion probe on gen1's self-play: every underpromotion, promoted both ways (top: gen2; below: gen1). Both finish in about a second, so the clip is 5 s of the final tables; hold the last frame. gen2: queen minus rook median +248 cp, the queen lower in 3 of 22 | `env NET=nets/gen2/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen2-games.jsonl; below: NET=nets/gen1/final.hnn python3 docs/results/raw/g10-promotion-probe.py data/gen2-games.jsonl` |
| 2026-10-30 | `g13-scout-nn-sf3190` | 2:00 | **The impostor (not HorizonNN):** the first scout run, labelled "nn" vs Stockfish 19 at UCI_Elo 3190, 10 s + 0.1 s. It was really HorizonClassic: the script sent EvalMode=NNUE before EvalFile, the engine refused the mode and stayed on Classic (stories, "The impostor"). It scored 7.5%; the real gen2 on the same openings scored 46.2% (`g13-scout-gen2-sf3190`). Keep it only for that before/after | `python3 testing/watch_match.py data/g13-anchor/nn-sf3190-10_0.1.jsonl` |
| 2026-10-30 | `g13-scout-gen2-sf3190` | 2:00 | rating scout, live: HorizonNN (gen2) vs Stockfish 19 at its strongest limited setting (UCI_Elo 3190), 10 s + 0.1 s, the real net this time (pre-flight checked). It ended +11 =15 −14 (46.2%); the impostor on the same openings scored 7.5% | `python3 testing/watch_match.py data/g13-anchor/nn-sf3190-10_0.1.jsonl` |
| 2026-10-30 | `g13-anchor-nn-live` | 3:00 | rating anchor, live: HorizonNN vs Stockfish 19 at UCI_Elo 3006, 60 s + 0.6 s a game: the measurement itself, the first three minutes (games are slow at this clock, so the board moves about once a second). That match ended +101 =26 −23 (76.0%), and the anchor put gen2 at about 3198 CCRL Blitz | `python3 testing/watch_match.py data/g13-anchor/nn-sf3006-60_0.6.jsonl` |
| 2026-10-30 | `g14-movetime-live` | 2:00 | the headline, live: HorizonNN (gen2) vs HorizonClassic at equal time, 50 ms a move, 7 workers. Recorded cast-only while the timed games ran, drawn afterwards (694 frames, 119.7 s). The match ended +526.7 ± 43.8 (gen2 +928 =52 −20): with equal time and nearly equal speed (1.04×), the net scores 95.4% | `python3 testing/watch_match.py data/g14-movetime-games.jsonl` |
| 2026-10-30 | `g14-game-820` | 0:25 | game 820 (replay, 50 ms match): the book walks Black's king to g6; gen2 plays 5...h6 (-1.30 at depth 10), and HorizonClassic sees mate in 7 at once: 6.f5+ Bxf5 7.exf5+ Kxf5 8.Qh5+ g5 9.Bh3+ Ke5 10.d4+ Kd5 11.Qf3+ Kc4 12.Na3#. The same mate at 100k nodes and at depth 10 | `python3 testing/watch_match.py --speed 1.5 data/g14-game-820.jsonl` |
| 2026-10-30 | `g15-perft-depths` | 0:11 | perft from the start position, live, one core: depths 1 to 7 appear as each finishes (20, 400, 8,902 ... depth 6 in 0.4 s, then a pause and depth 7 = 3,195,901,860 in about 11 s), the published counts underneath. G14 binary g14_1176c5d. Story: Counting to 3,195,901,860. Depth 7 lands in the last frame: hold it in the edit | `bash docs/results/raw/g15-perft-depths.sh` |
| 2026-10-31 | `g16-retrograde-solve` | 0:36 | the tablebase we didn't build in: K+R vs K then K+Q vs K solved backwards from checkmate, a frame per ply (real solver state, paced at 500 ms a ply; the real solve takes 3 s). The board shows how much of each lone-king square is solved, and the bars fill by moves to mate | `build/showcase/horizon_tablebase solve --watch 500` |
| 2026-10-31 | `g16-flawless` | 0:21 | the hardest rook ending (mate in 16, playout start hardest45): gen2 at 100k nodes on both sides, not one wasted move. The defender slips once, so it ends in 15 | `build/showcase/horizon_tablebase show gen2\,\ 100k\ nodes:\ mate\ in\ 16\,\ no\ move\ wasted K7/8/8/8/4k3/8/8/1R6\ w\ -\ -\ 0\ 1 b1b5\ e4d4\ a8b7\ d4d3\ b7c6\ d3e4\ c6d6\ e4f4\ b5e5\ f4g4\ d6e6\ g4f4\ e6f6\ f4g3\ f6f5\ g3f3\ f5g5\ f3g3\ e5f5\ g3h3\ g5f4\ h3g2\ f4g4\ g2h2\ g4f3\ h2g1\ f5h5\ g1f1\ h5h1 --ms 600` |
| 2026-10-31 | `g16-gen0-shuffle` | 0:13 | the same position, gen0 at 5k nodes on both sides: 115 moves wasted, and the fifty-move rule draws a game any club player wins | `build/showcase/horizon_tablebase show gen0\,\ 5k\ nodes:\ the\ same\ mate\ in\ 16 K7/8/8/8/4k3/8/8/1R6\ w\ -\ -\ 0\ 1 b1d1\ e4e5\ d1d2\ e5e6\ d2d8\ e6e7\ d8d1\ e7e6\ d1d4\ e6e5\ d4d8\ e5e6\ d8d1\ e6e5\ d1d7\ e5f6\ d7b7\ f6e6\ b7g7\ e6d6\ a8a7\ d6e6\ a7a6\ e6f5\ a6a5\ f5e6\ g7h7\ e6d6\ h7a7\ d6c6\ a5b4\ c6d6\ b4a3\ d6c5\ a7d7\ c5c6\ d7f7\ c6d5\ f7f4\ d5e5\ f4h4\ e5d6\ a3a2\ d6c5\ a2a1\ c5b5\ h4d4\ b5c5\ d4a4\ c5b6\ a4c4\ b6b5\ c4d4\ b5c6\ d4a4\ c6b5\ a4g4\ b5c5\ g4f4\ c5c6\ a1a2\ c6b6\ f4h4\ b6b5\ a2b1\ b5c5\ b1a2\ c5d6\ h4h5\ d6c6\ a2a1\ c6b6\ h5h2\ b6b5\ h2h4\ b5a5\ h4c4\ a5b5\ c4f4\ b5a5\ f4f1\ a5b5\ f1c1\ b5a5\ c1c2\ a5b5\ a1b2\ b5b6\ c2f2\ b6b5\ f2f4\ b5a5\ b2a2\ a5b5\ f4h4\ b5c6\ h4h1\ c6c5\ h1a1\ c5b4 --ms 120` |
| 2026-10-31 | `g16-classic-hangs` | 0:21 | the same position, HorizonClassic at 5k nodes on both sides: 72 moves wasted, then it hangs the rook | `build/showcase/horizon_tablebase show HorizonClassic\,\ 5k\ nodes:\ the\ same\ mate\ in\ 16 K7/8/8/8/4k3/8/8/1R6\ w\ -\ -\ 0\ 1 a8b7\ e4d3\ b7c6\ d3d2\ b1b7\ d2d3\ b7c7\ d3e2\ c6d6\ e2e1\ c7c2\ e1d1\ c2h2\ d1e1\ h2c2\ e1d1\ c2h2\ d1e1\ h2a2\ e1d1\ d6c7\ d1e1\ a2a8\ e1d1\ a8a2\ d1c1\ a2e2\ c1d1\ e2e7\ d1d2\ e7e5\ d2d3\ e5b5\ d3e2\ b5e5\ e2d2\ e5e6\ d2d3\ c7d7\ d3d2\ e6e5\ d2d3\ e5e6\ d3d2\ d7c6\ d2d3\ c6c7\ d3d2\ c7d7\ d2d3\ e6e5\ d3d2\ d7c7\ d2d3\ e5e7\ d3d2\ e7e6\ d2d3\ c7c6\ d3d2\ e6e5\ d2d1\ e5e7\ d1d2\ e7e6\ d2d1\ e6e5\ d1d2\ e5e7\ d2d3\ c6d6\ d3c3\ e7d7\ c3d3\ d7e7\ d3c2\ e7a7\ c2d2\ a7e7\ d2c3\ d6c6\ c3d3\ e7e6\ d3d2\ e6h6\ d2e2\ h6d6\ e2f3\ d6d3\ f3f2\ d3d8\ f2e3\ d8b8\ e3d2\ b8e8\ d2d1\ e8e1\ d1e1 --ms 200` |
| 2026-10-31 | `g16-mate-that-wasnt` | 0:25 | the bug the tablebase found: real game 56:1 of ledger row 75 (10 s + 0.1 s), gen2 is Black with rook against king. It reports forced mate at depth 1 from its hash table, the true distance never reaches zero, and the game ends drawn by repetition | `build/showcase/horizon_tablebase show gen2\ claims\ a\ forced\ mate\ \(real\ game\,\ 10\ s\ +\ 0.1\ s\) 8/8/7r/3K4/8/8/8/7k\ w\ -\ -\ 0\ 64 d5e5\ h1g2\ e5f5\ g2f3\ f5e5\ f3g4\ e5e4\ h6h5\ e4e3\ h5e5\ e3d4\ g4f4\ d4d3\ e5e4\ d3d2\ f4f3\ d2d3\ e4g4\ d3d2\ g4d4\ d2c2\ f3e3\ c2c3\ d4e4\ c3b2\ e4e5\ b2c1\ e5e4\ c1b2\ e4e5\ b2c1\ e5e4\ c1b2 --claims -\ -\ 29\ 28\ 27\ 26\ 25\ 22\ 21\ 14\ 13\ 9\ 13\ 10\ 13\ 10 --ms 650` |
| 2026-10-31 | `g16b-mate-that-was` | 0:18 | the same position as g16-mate-that-wasnt, played by the fixed engine (gen2 vs Classic, 250 ms a move, fresh hash): 14 moves to mate, the claims counting down honestly where the buggy game shuffled to a repetition. Not the same conditions as the real game, whose hash was warm | `build/showcase/horizon_tablebase show the\ same\ position\,\ after\ the\ fix\ \(250\ ms\ a\ move\) 8/8/7r/3K4/8/8/8/7k\ w\ -\ -\ 0\ 64 d5e5\ h1h2\ e5e4\ h6h5\ e4f4\ h2g2\ f4e4\ g2g3\ e4d3\ g3f4\ d3d2\ h5h3\ d2e2\ h3e3\ e2d2\ f4f3\ d2c1\ e3e2\ c1b1\ f3e3\ b1a1\ e3d3\ a1b1\ d3c3\ b1a1\ c3b3\ a1b1\ e2e1 --claims -\ 17\ 15\ 14\ 13\ 11\ 10\ 8\ 6\ 5\ 4\ 3\ 2\ 1 --ms 650` |
| 2026-12-04 | `g23-timed-live` | 3:00 | time-management fix, live: HorizonNN with the fix vs without it, 60 s + 0.6 s (G23). **Not usable:** the viewer shows games once they finish, and no 60 s + 0.6 s game ended in the first 3 min, so it is the waiting screen throughout. Rendered after the match; kept only as the record. Use `g23-timed-replay` | `python3 testing/watch_match.py data/g23-timed.jsonl` |
| 2026-12-04 | `g23-timed-replay` | 1:30 | time-management fix (G23), replay of the finished match file (recorded after the match; the screen says "finished" and "Match over. Still replaying"): HorizonNN with the fix vs without it, 60 s + 0.6 s, the final scoreboard +88 =153 −59, Elo +34 ± 22 (ledger row 87), with the real games replayed move by move, decisive ones first | `python3 testing/watch_match.py data/g23-timed.jsonl` |
