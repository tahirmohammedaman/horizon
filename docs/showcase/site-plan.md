# The showcase site: plan

Written in G15 (2026-10-30), to be built in G17, its clips encoded in R6
(moved up from G22, 2026-11-03), extended with Play (G20)
and Download (G21), and published in G22. The user's choices and their
reasons are D53 and D54. The material is everything else in this folder and
in `docs/results/`. The site makes it readable; it doesn't add claims of its
own.

## What was decided (D53)

| question | choice | consequence for the build |
|---|---|---|
| form | **Astro, a custom layout** | chapters are long-form MDX pages, not a manual; positions are interactive inline |
| hosting | **Cloudflare Pages, repo stays private** | built locally, uploaded with `wrangler pages deploy`; nothing on the site may link into the repo |
| clips | **web-size mp4s on the site** | re-encoded from the 1440p masters, outside git, uploaded with the build |
| evidence | **the site carries its own evidence** | the build copies `docs/results/`, renders every cited source file, and publishes the cited decisions |
| playing it (D54) | **in the browser, through WebAssembly** | both engines run on the visitor's machine; no server, and hosting stays free |
| using it elsewhere (D54) | **both engines as UCI downloads** | a Download page with builds, checksums and a short try-it guide |

## How it is built

A new `site/` (Astro, its own `package.json`; node 20 via fnm as for `web/`).
It is separate from `web/`, the local app that needs the backend and is not
deployed. The site is static: whatever plays on it runs in the visitor's
browser.

**One source of truth.** The prose and facts stay where they are kept now:
`stories.md`, `games.md`, `recordings.md`, `docs/results/**`. The site reads
them at build time:

- A loader splits `stories.md` at each `### ` into one entry per story
  (slug from the title), with its three layers. Chapters are MDX files in
  `site/src/chapters/` that hold only the connecting prose and place
  components: `<Story slug>`, `<Game file n>`, `<Clip name>`, `<Position fen>`,
  `<Chart>`. A story is fixed once in `stories.md` and every page follows.
- Fan and technical reader: the hook is always shown and "Under the hood"
  opens under it (a `<details>`, open by default on wide screens, a choice
  for G17). Evidence is a row of links at the foot of each story.

**Evidence that resolves (the honesty rule, on a private repo).**

- `docs/results/` is copied to `/evidence/results/`. Markdown (ledger,
  studies, datasets, timeline) is rendered as pages. Logs and scripts are
  served as text, `.jsonl.gz` as downloads, and the replay `.html` pages
  as they are.
- Links are rewritten: `../results/X` becomes `/evidence/results/X`.
  Backticked repo paths in Evidence lines that exist on disk (e.g.
  `tests/perft_test.cpp`) become `/source/<path>`: read-only,
  syntax-highlighted (Shiki), with the commit they were built from.
- `Dnn` becomes `/decisions#dnn`. The decisions page is built from a new
  tracked `docs/showcase/decisions.md`: the cited entries only (26 today:
  the stories cite D5, D14, D15, D18, D21, D23, D26–D28, D30, D31, D33,
  D36–D39, D44, D45, D48, D49, D51, D52; the README and other pages add D3,
  D4, D46, D47; plus D53), tidied for an outside reader. Machine
  paths and session process notes come out, and the reasoning stays. It
  is written in G17 from `docs/internal/DECISIONS.md`.
- Four Evidence lines cite `HISTORY` (gitignored). G17 re-points each
  one to a tracked file (mostly `studies/bugs-found-by-playing.md`) or
  to a decision.
- **A build check fails on any evidence link that does not resolve.**
- **Redaction, on the copy only:** 70 files under `docs/results/` and
  `docs/showcase/` hold local paths or the WSL user name
  (`C:\Users\…`, `/mnt/c/Users/…`). The copy step rewrites them to
  `<repo>` / `<home>`; the originals are never edited. G22 greps the
  final `dist/` for any that slipped through before uploading.

**Boards.** A position is drawn by the existing `web/src/board/Board.tsx`
(it reads only the placement field of a FEN, no rules) as a React island.
Whole games use the replay pages that `testing/export_games.py` already
makes (self-contained, 0.3–0.8 MB each), linked or framed per game. They
have no deep link to one game yet, so G17 adds `#game-N`.

**Clips.** `site/scripts/encode-clips.sh` (WSL, the Windows ffmpeg as
`record_run.sh` uses) reads `$HORIZON_MEDIA_DIR/*/*.mp4` and writes
`site/public/media/<name>.mp4` (gitignored): 1920×1080, H.264, CRF about 24,
`+faststart`, no audio. Plus a poster from the **last** frame, because
several clips end on their result ("hold the last frame"). Cloudflare
Pages takes at most 25 MiB a file. The masters are 1440p CRF 16 and only
one is over today (`g13-sprt-live`, 30.6 MB); every clip is checked after
encoding. (R6, 2026-11-04: all 37 encoded at CRF 24, the largest 12.85 MiB; the
script runs from Git Bash too, and the still is the last frame *with
anything on it*, since five clips end on a cleared screen.)

**Charts.** Drawn at build time as inline SVG from numbers that each cite
a ledger row (load the `dataviz` skill first). Candidates: the rating
ladder (M3 → M9 → gen0 → gen2 → the anchor); M5's nodes at depth 7, on a log
scale; the five tricks alone against together; the M7 term ladder;
training loss curves from the raw logs; Classic against NN three ways,
NPS beside each.

**Deploy (G22, with the user's OK each time).** `npx wrangler login`
(interactive: the user runs it with `!`), then
`npx wrangler pages deploy site/dist --project-name horizon` from Windows.
No CI deploy, because the mp4s are not in git.

## The site map

- **Home.** The pitch in one screen: two engines, one search, only the
  evaluation differs. HorizonNN about 3198 and HorizonClassic about 2800
  on CCRL Blitz (±~100 calibration); +541 ± 48 at equal time; NPS 1.04×.
  The hero is the `g14-movetime-live` clip. Two buttons under it: **Play
  it** and **Download it** (added by G20 and G21; no stubs before then).
- **Play** (G20): play either engine in the browser, or watch Classic
  against NN live. See "Using the engines" below.
- **Download** (G21): both engines for your own GUI or matches.
- **Chapters 1–10** (below), each a single long page.
- **Games**: every game in `games.md`, by chapter, each with its board and
  replay link.
- **Clips**: every row of `recordings.md`, with the poster, length and what's
  on screen.
- **Evidence**: the results record (ledger, studies, timeline, datasets,
  raw), as above.
- **Decisions**, **Source**: as above.
- **Method**: the honesty rules (measured, not guessed; "not recorded"),
  how the results record and this site were kept, and how the clips were
  filmed (D47).

## Using the engines (D54)

**Play.** A React island in `site/src/play/`, reusing the board, eval bar,
move list and search stats from `web/src/`. Each engine is a WebAssembly
module in its own Web Worker, so the page never freezes. The visitor picks
HorizonClassic or HorizonNN, a colour and a level, and can flip the board,
resign, start again and download the PGN. A panel shows what the engine is
thinking (depth, score, line, nodes per second). **Watch** runs Classic
against NN in two workers, both searches on screen.

- No chess in TypeScript (D5): legal moves and SAN come from the engine's
  `moves` command, the end of the game from `status`.
- The page says plainly that it runs on the visitor's device, that nothing
  is sent anywhere, and what the browser costs in strength compared with the
  published native ratings (G18's measurement).
- Level names carry a rating only if G19 measured it.

**Download.** One page, one screen to a first game:

- Windows x64 and Linux x64 archives (macOS is the user's call in G21),
  each with both engines, a short readme, the MIT licence and checksums.
- What you're getting: the ratings and how they were measured, single
  thread, needs an AVX2 CPU (about 2013 or newer), and the warning Windows
  shows for an unsigned program, explained rather than hidden.
- **Try it in two minutes:** add an engine to a free GUI (Cute Chess is the
  worked example), play it yourself, then HorizonNN against HorizonClassic.
  A check that it works: `bench 13` must print 3977846 nodes.
- **Against other engines:** the same steps with Stockfish, which people
  fetch themselves (it is never bundled).
- **Reproduce our result:** the one `cutechess-cli` command and the opening
  book behind the +541, with what score to expect and how many games
  it takes to see it. The site's claim becomes something a reader can check.

## Chapters

Each lists its stories (titles as in `stories.md`), games (`games.md` file
and number), replay pages, clips (`recordings.md` names) and charts. All
45 stories have a place.

1. **Two engines, one search.** The experiment: one C++ search, two
   evaluations, so the difference between the engines is the evaluation
   alone. What Elo is, in one paragraph, and what "+541" means as a
   score (95.8%). Teaser clip: `g14-movetime-live`. No stories; this is
   the frame.
2. **Teaching a program the rules.** *Magic numbers, found once* ·
   *Two characters that hid every header* · *Counting to 3,195,901,860* ·
   *The referee who doesn't know the rules* · *The castling move that
   forgot it gave check* · *The engine that played two moves late* ·
   *Drawn one move too early*. Clip: `g15-perft-depths`. Position: the
   castling-check position from `tests/movegen_test.cpp`. The lesson that
   carries through the project: the bugs that mattered were found by
   playing games, not by the unit tests.
3. **Thinking faster by thinking less.** *Five tricks, worth more
   together than apart* · *A prediction that came true* · *The mirror
   image that took three times as long*. Charts: nodes at depth 7 (72.4M →
   11.6M → 198k); the ablation bars. Positions: the mirror pair side by
   side.
4. **How do you know it's better?** *Stopping as soon as you know* ·
   *Exactly 50%: the experiment that measured nothing* · *Random openings
   aren't fair* · *Testing the testers* · *Throwing away the evidence to
   report it* · *The logs that were wiped overnight* · *The draws that were
   really a win and a loss*. Clip: `g11-sprt-live` (the LLR crossing its
   bound). A small explainer of pairs and the pentanomial.
5. **What a chess player knows (HorizonClassic).** *Knowing where pieces
   belong is worth 337 Elo* · *King safety made it 255 Elo worse* · *The
   tuner that believed a hundred positions* · *The number that looked like
   a bug and won* · *The bitboard nobody read*. Chart: the M7 term ladder,
   then M9 (+37 ceiling → +112.6). Clip: none (pre-recording); see the shot
   list's re-run ideas.
6. **A net that learned from Stockfish's homework (gen0).** *Thirty-five
   pieces on a chessboard* · *A net that learned from Stockfish's homework*
   · *It sees it coming six moves earlier* · *Is the fast engine computing
   the same thing as the trainer?* · *The GPU was waiting for the CPU*.
   Games: `20k` 599, 7, 119; `50ms` 446, 958, 299. Replays:
   `studies/gen0-replays.html`. Clips: `gen0-train-timelapse`,
   `gen0-gpu-starved`, `g11-parity`. Chart: gen0's loss curve.
7. **Learning from itself (self-play).** *1.5 million games against
   itself* · *A queen up, and it can't win* · *It would rather have a rook*
   · *The child beats the parent* · *The child plays itself* · *The
   grandchild barely beats the child* · *Learning to push the king into the
   corner* · and, as a "behind the camera" aside, *The film that lasted a
   tenth of a second*. Games: `gen1` 83843, 69469, 20735; `g1-20k` 599
   (the same thirteen moves, one generation later, beside gen0's);
   `g1-50ms` 319; `gen2` 442256; `sprt` 859, 1339–1340. Replays:
   `gen1-replays.html`, `gen2-replays.html`. Clips: `gen1-selfplay-viewer`,
   `gen1-htop-datagen`, `g10-game-83843`, `g10-promotion-probe` /
   `g11-promotion-probe-held` / `g13-promotion-probe` (the rook preference
   fading over three nets), `g10-fix-lone-king`, `gen1-train-live`,
   `gen1-gpu-live` (beside `gen0-gpu-starved`), `g11-sprt-live`,
   `g11-classic-live`, `gen2-htop-datagen`, `g12-game-442256`,
   `gen2-train-timelapse`, `g13-sprt-live`, `g13-movetime-live`,
   `g13-parity`. Chart: Elo by generation.
8. **Meeting Stockfish.** *The impostor* · *3200: the first real number* ·
   *The queen that wanted to die* · *Knowing when to stop*. Replays:
   `rating-anchor-replays.html`. Clips: `g13-scout-nn-sf3190` then
   `g13-scout-gen2-sf3190` (the before and after), `g13-anchor-nn-live`.
   Chart: the anchor fit with its error bars.
9. **The comparison.** *Same speed, one move deeper, 541 points stronger*
   · *The opening that hands over the king*. Games: `cmp-50ms` 820,
   `cmp-5k` 352. Replays: `comparison-replays.html`. Clips:
   `g14-movetime-live`, `g14-game-820`. Chart: three ways (time, nodes,
   depth) with NPS.
10. **The road not taken.** *The tablebase we didn't build* · *Worse than a
    random move* · *The mate that wasn't* · *The afternoon the laptop was
    unplugged*. Games: `hardest45`, `cmp-clock` 56:1, the same rook after the
    fix. Clips: `g16-retrograde-solve`, then `g16-flawless`, `g16-gen0-shuffle`
    and `g16-classic-hangs` (one position, three engines), then
    `g16-mate-that-wasnt` and `g16b-mate-that-was` side by side. Charts: mean
    eval by true distance to mate (gen0, gen1, gen2, Classic;
    `raw/g16-evalmap.log`); hardest positions mated at 5k; claimed-mate draws
    before and after (8 → 0, 12 → 0). **The ending is the fix (D55):** the
    referee built for fun found a real bug, the engine was fixed, and the same
    matches were played again. The Method page says plainly that the ratings
    were measured on the binary before the fix, and why that's safe (0 of 227),
    and that the fix's Elo gain is inside the error bars.

## Decided in G17 (2026-11-03)

- **The look:** the video's house style, kept (the author's choice): the
  dark terminal palette, JetBrains Mono for headings and numbers, Inter for
  the prose, the net blue and Classic orange as on the replay pages. A light
  theme follows the reader's system setting.
- **"Under the hood"** starts open on wide screens and closed on phones (the
  author's choice); without JavaScript it stays open.
- **Built on Astro 7.3.8 and node 22.23.4**, not node 20: Astro 5, the last
  line on node 20, carries published advisories fixed only in 6 and 7. `web/`
  stays on node 20.
- Clips go to `site/public/media/` (gitignored), not `site/media/`, so the
  build serves them with no copy step.
- Games are replayed from one page, `docs/showcase/replays/games.html`
  (`site/scripts/make-replays.sh`), holding exactly the games in `games.md`;
  `export_games.py --pick` chooses them, and every replay page opens on
  `#game-N` or `#label/game-N`.
