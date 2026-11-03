# Design: The Record

The site's visual system (D57, chosen by the author on 2026-11-03 from three
rendered directions; the screenshots are in `docs/showcase/redesign/`).
Product facts are in `PRODUCT.md`; the home page's direction contract is in
`.impeccable/surfaces/src-pages-index-astro.md`. The code is the authority
for exact values: `src/styles/site.css` (tokens, frame, components),
`src/layouts/Base.astro`, `src/components/GameFigure.astro`.

## The idea

The site is the project's lab record: a measured experiment, written up,
where every claim carries a reference mark that leads to its evidence. It
refuses the dev-tool dark landing page (stat strip, equal cards, terminal
costume) that the first version had. The clips keep the video's terminal
house style (D47); the site around them doesn't.

## The world

- **Paper.** The page margins are graph paper (24 px cells, `--ground` +
  `--grid`); the reading sheet is plain (`--sheet`) with a 2 px red margin
  rule (`--rule`) down its left edge. The grid never sits under text.
- **Ink.** `--ink`, `--ink-2` (secondary text), `--ink-3` (captions, the
  faintest text allowed; AA on the sheet in both themes), `--hair` (rules
  between rows).
- **The engines' inks.** `--nn` blue, `--classic` orange. Used only to
  mean HorizonNN or HorizonClassic, always beside the name (never colour
  alone). Not for links, accents, categories or chart groups.
- **The red rule.** `--rule` is the record's annotation colour: the margin
  rule, reference marks `[a]`, labels such as "Results", "Evidence",
  "Recording", link underlines, chapter numbers. Never for body text.
- **Night copy.** Dark mode is the same sheet under a lamp, from the
  reader's system setting. Every token has a dark value; nothing is
  hard-coded.

## Type

| role | face | how |
|---|---|---|
| titles, figure heads, nav, labels | Archivo Variable (`--display`) | heavy (760 to 860) and condensed (`font-stretch` 68 to 90%); the home h1 in capitals; labels in small capitals-style uppercase with 0.07 to 0.08em tracking |
| reading text | Source Serif 4 Variable (`--serif`) | 18 px base, line height 1.6, measure 40rem, optical sizing on |
| data, notation, reference marks, code | JetBrains Mono Variable (`--mono`) | never for headings or running text |

Scale: `--t-xs` .78rem, `--t-sm` .875rem, `--t-base` 1.125rem, `--t-lg`
1.3rem, `--t-h3`, `--t-h2`, `--t-h1` fluid (h1 up to 5.75rem). Headings
balance; display line height 0.94 to 1.04; anything that can wrap to two
lines gets at least 1.3. All fonts are self-hosted from `@fontsource-variable`
packages, pinned; the two first-screen faces are preloaded in Base.

## The frame

- **Running head** (sticky): "Horizon · a record of two chess engines", and
  four items: Chapters, Stories, Games, Evidence (Play and Download join in
  G20/G21). The current page is underlined in red. Clips, Decisions and
  Method live in the footer.
- **Grid:** `[gutter] [sheet ≤ 66rem] [notes ≤ 17rem] [gutter]`. Below
  68rem the notes column folds away and margin notes follow the sheet,
  still on the sheet, still with the red rule.
- **Breadcrumb trail** at the top of the sheet (`trail` prop on Base). No
  eyebrow labels above headings anywhere.
- **Reading column:** `.prose` caps text at the measure; figures (charts,
  games, clips, boards) may use the whole sheet.

## Components

- **Reference marks and margin notes.** `<a class="ref" href="#note-x">x</a>`
  renders `[x]` in red mono; the note is an `<li id="note-x">` in an
  `<ol class="notes">` placed in Base's `notes` slot. A note says what was
  measured and links to the evidence.
- **Results table** (home): ruled, a red caption, the number large in
  Archivo with tabular figures, the context in serif with its reference mark.
- **Story:** an entry under a 2 px ink rule; the hook; "Under the hood" as a
  `<details>` (closed everywhere, remembered per session, open without JS)
  with a drawn red chevron; "Evidence" label in red.
- **Game:** board and entry side by side under a 1 px ink rule; the board
  has a 2 px ink frame.
- **GameFigure** (Fig. N): a recorded game the reader steps through. Board,
  controls (first, back, play, forward, last; drawn SVG icons, 44 px),
  the moves as buttons, and both engines' latest recorded scores as two
  centred bars (White above zero, Black below; ±3 pawns full scale, mate
  fills). Only recorded data; arrow keys step.
- **Clip:** until the mp4 exists, a dashed "Recording" slip with the name,
  length and date, not an empty 16:9 frame.
- **Contents:** the chapter list as a ruled two-column table of contents,
  red chapter numbers in mono.
- **Board:** `site/src/board/` themed by CSS classes (`sq-l`, `sq-d`, `pw`,
  `pb`, `co-l`, `co-d`, `last`) over its attribute colours.

## Motion

One authored moment per page: the red margin rule draws down the sheet on
arrival (900 ms, strong ease-out, a pseudo-element so content is never
hidden). In Fig. N a single step slides the moved piece along its recorded
squares (260 ms ease-out) and the score bars ease to their new value
(320 ms). Buttons press to 0.96. Hover effects only on hover-capable
pointers. `prefers-reduced-motion: reduce` removes all of it: instant
placement, no transitions.

## Rules

- The redesign adds no claims: numbers and words come from the record
  (stories.md, games.md, recordings.md, docs/results/).
- No chess logic in the site (D5): figures redraw recorded positions.
- AA contrast in both themes; visible focus (2 px ink outline, 3 px offset);
  targets ≥ 44 px for nav and controls; no horizontal scroll at 390 px.
- No kickers above headings, no card grids, no coloured side stripes on
  boxes, no gradient text, no glass, no monospace as decoration.
- The graph-paper background is deliberate: impeccable's detector flags it
  as an advisory (`codex-grid-background`); it stays in the margins only.
