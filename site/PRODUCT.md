# Product

<!-- impeccable:product-schema 1 -->

Written 2026-11-03 at the start of the site redesign, from facts the author
had already confirmed in the project's own records: the CLAUDE.md
instructions (learning showcase, honesty rules), `docs/showcase/README.md`,
`docs/showcase/site-plan.md`, and decisions D46, D47, D53, D54 and D56 in
`docs/internal/DECISIONS.md`. Nothing here is a new claim.

## Platform

web

## Users

Two readers, one site (D46):

- **The chess fan.** Enjoys chess, doesn't read code. Likely arrives from the
  planned YouTube video (D47) or a shared link, often on a phone. Comes for
  the stories: the bugs, the surprises, the games, the net that beat its
  handcrafted twin. Must never meet jargon that isn't explained in the same
  sentence.
- **The technical reader.** An ML or systems engineer. Comes for the
  mechanism: search, tuning, NNUE training, SIMD parity, statistics of
  engine testing. Wants the numbers and wants to check them.

Every story is written in three layers for this reason: the hook (for the
fan), "Under the hood" (for the engineer), and the evidence.

## Product Purpose

The public face of Horizon: two chess engines sharing one C++20 search,
differing only in evaluation (HorizonClassic, handcrafted and tuned;
HorizonNN, an NNUE net trained partly on its own self-play). The site tells
the story of building both, in ten long-form chapters, and shows what the
difference was worth. Success: a fan reads a chapter for fun and remembers a
story; an engineer learns something and can verify every number.

Later phases add **Play** (both engines in the browser through WebAssembly,
G20) and **Download** (both as UCI engines, G21). No stubs for them before
they exist.

## Positioning

A controlled experiment told as a story: same search, same speed, only the
judgement differs, and the answer is measured (+541 ± 48 Elo for the net at
equal time). And the site carries its own evidence: every number links to the
ledger row, raw log, study, decision or source file behind it, published from
a private repo. A neighbouring engine blog can't truthfully copy either.

## Operating Context

- Static site, Astro 7, built locally and uploaded by hand to Cloudflare
  Pages (D53). No server, no tracking, no analytics.
- Content is read from the repo at build time: `docs/showcase/stories.md`
  (45 stories), `games.md` (19 games), `recordings.md` (37 clips),
  `decisions.md`, and `docs/results/**` (ledger, studies, timeline,
  datasets, raw logs). Chapters (`site/src/chapters/*.mdx`) hold only
  connecting prose and placed components.
- `pnpm build` copies the evidence, builds, and fails on any broken link or
  leaked local path.
- Clips are terminal recordings of real runs in the video's house style
  (D47), shown as web-size mp4s from G22; until then each is a titled frame.

## Capabilities and Constraints

- **No chess libraries anywhere** (D5). Boards are drawn by the project's own
  `site/src/board/` from the FEN placement field; full games replay from the
  project's own replay pages.
- Static, self-hosted fonts, exact pinned dependency versions; a new
  dependency is the author's call.
- Fast and accessible: `prefers-reduced-motion`, keyboard navigation, WCAG AA
  contrast, readable at phone width.
- The redesign changes presentation only. It adds no claims of its own.

## Brand Commitments

- Names: **Horizon**, **HorizonClassic**, **HorizonNN**. The engines are
  identified by colour throughout the project's replay pages and clips: the
  net blue, Classic orange.
- The clips keep the video's terminal house style (D47); that style governs
  the footage, not necessarily the site around it (the site's own look is
  the subject of the redesign, see DESIGN.md).
- Voice: plain, exact, a little dry. Numbers quoted exactly with their error
  bars; guesses called guesses; "not recorded" rather than an estimate.

## Evidence on Hand

- 45 stories in three layers, 19 hand-checked games with final positions and
  replay links, 37 clip rows (mp4s arrive in G22), charts drawn from ledger
  rows, 36 published decisions, the full results record.
- Headline numbers (each with its source): HorizonNN about 3198 and
  HorizonClassic about 2800 on CCRL Blitz (± 28 / ± 41, plus ± ~100
  calibration; rating-anchor study); +541 ± 48 at equal time, 95.8% score
  (ledger row 85); NPS ratio 1.04× (comparison study).
- Absent and not to be invented: testimonials, press, user counts, any rating
  for a browser level until G18/G19 measure it.

## Product Principles

1. **Show, then explain, then prove.** Hook, mechanism, evidence, in that
   order, every time.
2. **Every number is a link.** If it can't be traced, it doesn't appear.
3. **The difference is the subject.** Classic against NN, one search, two
   judgements: the site should make that contrast felt.
4. **Real material only.** Real games, real positions, real footage, real
   bugs. Nothing mocked.

## Accessibility & Inclusion

WCAG AA contrast in both colour schemes; full keyboard navigation with
visible focus; reduced motion respected; engine identity never carried by
colour alone (names or labels accompany blue and orange); charts carry a
table view.
