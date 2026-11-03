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
- **The chapter page (R2).** A title block (h1, lede, a ruled line of
  counts: chapter n of 10, stories, games, figures); the prose; a close
  that opens the next chapter (its number in red mono, title, blurb). In
  the notes column a sticky contents rail on a sheet-coloured slip under a
  2 px ink rule: sections, stories, and games and charts by figure number,
  the current place marked with a small red square. Below 68rem a fixed
  "In this chapter" button opens the same list as a bottom sheet.
- **Reading progress:** ink (4 px) drawn down the red margin rule from the
  top of the window, by a scroll timeline (a script where unsupported).
- **Glossary terms:** the first use of a term in a chapter is a button
  set as the word with a dotted red underline. Its definition
  (`docs/showcase/glossary.md`) is a margin note when the sheet is at
  least 55rem wide (the sheet is a size container), floated into the
  sheet's own right margin beside its paragraph; otherwise a popover slip
  at the foot of the window. In a game's entry it is always the slip.
- **Evidence as a margin note:** in a chapter, a story is a two-column grid
  when the sheet is wide: the text at the measure, and beside it the
  evidence (reference mark, "Evidence" label, links) and any definitions.
  The hook ends with the mark. Narrow, the evidence line stays at the foot.
- **Figure numbers:** Fig. 9.1 in red mono, per chapter, for charts,
  games, clips and positions, in reading order; a game's clip sits inside
  its figure as "Footage" and takes no number.
- **Chapter games** are GameFigures with the full games.md entry: board,
  controls, judgement and moves on the left, the entry on the right (from
  52rem); narrow, the title, then the board with its judgement and moves,
  then the entry. Long move lists scroll in a sunk box.
- **Chart inks:** bars are `--ink-2` by default, `--ink` for the headline,
  `--draw` for a diagnostic; blue or orange only for one engine's own
  measurement.
- **Clip (R3):** a plate. A head line: "Recording" (or "Footage" inside a
  game's figure) in red, the name in mono, the length and date to the
  right. Then the film in a 16:9 frame (2 px ink, the terminal's dark
  behind it, the clip's last frame as its poster) once G22 encodes it into
  `public/media/`, or until then a dashed slip that links the source cast,
  never an empty 16:9 frame. The caption carries the figure number. On the
  Clips page (`detail`) it adds the command filmed and "Told in". The
  frame's class is `.film`: `.frame` is the page's own layout grid.
- **Contents:** the chapter list as a ruled two-column table of contents,
  red chapter numbers in mono.
- **The banks (R3): Stories, Games, Clips.** A title block like a
  chapter's (h1, lede, a ruled line of counts); a page contents list in
  the same ruled form (`.page-contents`, a wider number column for
  ranges such as G.1–6); sections under a 4 px ink rule (`.bank-h`) with
  a red mono number; and, on Stories and Games, the chapter's rail and
  jump menu (`Rail.astro`, "On this page"). Every entry keeps its
  stories.md / games.md slug as its anchor.
- **Told in:** under a story, game or clip outside the chapters, "Told in
  chapter 7 Fig. 7.3" in uppercase Archivo, linked to its place there
  (`whereTold()` in `lib/chapter.ts`).
- **Games page figures:** every games.md entry, numbered Fig. G.1 onward
  for that page, in the chapter form; an entry that is a position, not a
  recorded game, shows its board with the same number. The file legend
  is folded into "How to read a game here".
- **404:** "No entry at this address", the address in mono, the nearest
  entries as a ruled list with marks [a] to [e] (matched by edit distance
  against `dist/site-index.json`, written by `scripts/site-index.mjs`
  after the build), then the chapter contents.
- **Board:** `site/src/board/` themed by CSS classes (`sq-l`, `sq-d`, `pw`,
  `pb`, `co-l`, `co-d`, `last`) over its attribute colours. Since R3 a
  board is one light rect, one path for the 32 dark squares, its pieces
  as `<use href="#hz-p">` of the six outlines Base draws once per page
  (`PieceDefs`), inside `g.pieces`, and click targets only when it takes
  moves: about 4.5 KB instead of 21 KB. Figures start (and fetch long
  records) when the reader comes near; with scripts on, their controls
  keep their room before that (`:root.js`), so nothing shifts.

- **The record's own pages (R4).**
  - *Row links:* "row 85" anywhere links to `#row-85` of the rendered
    ledger. The row arrives tinted (`--last` at 24%), its number in red
    with a 3 px red mark at its left edge, below the pinned table head.
  - *Tables from the record:* each sits in a `.table-wrap`. Wide enough,
    the head is sticky under the running head (`--head-h`). When the
    sheet is under 46rem, a table of five or more columns scrolls
    sideways in its wrapper, with a 46rem minimum, a notes column of at
    least 19rem, a "9 columns · scroll sideways" line above it and shades
    at the edges. The ledger's `#` column stays pinned. A head can't
    stick to the page inside a scroller, so on phones it doesn't. A table
    with an empty first header cell gets row headers (`th scope=row`).
  - *Cited in:* a "Cited in" label in uppercase Archivo, then the places
    that link here, separated by middots: chapters, stories, games,
    clips, ledger rows and decisions in mono, studies, records. A long
    list folds after six ("and N more"). Each link is at least 24 px
    tall. In the compact form, on a file row, the label is for screen
    readers only until the row stacks.
  - *Evidence, as the appendix:* a title block, a page contents list,
    then three ruled lists. The record lists ledger, timeline, datasets
    and commit map, each with the README's own description and a count.
    The studies are numbered A.1 onward in the order the work happened.
    The raw files are grouped by phase under a 2 px ink rule (red mono
    phase, title, file count and size). Each file row shows the name in
    mono, the type in small caps, the size, and its citations; below
    44rem the row stacks. Then the README's rules for keeping the record.
  - *Decisions:* grouped by theme (the "## " headings in decisions.md),
    sections like the banks. Each entry sits under a 2 px ink rule like a
    story: the number in red mono, the title in Archivo, the date and
    status line with small-caps labels and ordinary-case values, then
    the body and "Cited in". An entry arrived at by link has its heading
    tinted.
  - *Source pages:* the path in mono (folders in `--ink-3`), the file
    name as the h1 in Archivo, a ruled meta line (language, lines,
    commit), and "Cited in". Then the code, with numbers in a ruled
    gutter; a line the site cites has its number in red with a red
    gutter rule, and a line arrived at by link is tinted.
  - *Code colours:* Shiki's css-variables theme, coloured by `--code-*`
    tokens. Plain text and functions are ink, keywords ink at 650,
    comments `--ink-3` in italic, strings a green (#2f6b3c / #9cc9a3),
    numbers a plum (#7b3a6c / #d8a6cc), punctuation `--ink-2`. Neither
    hue is an engine's ink or the red.

## Motion

One authored moment per page: the red margin rule draws down the sheet on
arrival (900 ms, strong ease-out, a pseudo-element so content is never
hidden). In Fig. N a single step slides the moved piece along its recorded
squares (260 ms ease-out) and the score bars ease to their new value
(320 ms). Buttons press to 0.96. On a chapter (R2): a definition slip rises 0.75rem
and fades in (240 ms), the jump sheet slides up (280 ms), the rail's
current-place square scales in (200 ms), and a margin note the reader
points at from its word flashes the highlight once (1.2 s). Hover effects only on hover-capable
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
