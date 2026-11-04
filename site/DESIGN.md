---
name: "Horizon: The Record"
description: "The site as the project's lab record: a measured experiment, written up, every claim with a reference mark that leads to its evidence."
colors:
  ground: "#eceee9"
  grid: "#d6dbd3"
  sheet: "#fafaf7"
  sunk: "#f0f1ec"
  ink: "#15171a"
  ink-2: "#464c54"
  ink-3: "#5c636c"
  hair: "#d3d7cf"
  rule: "#c0392b"
  nn: "#1f56c0"
  classic: "#b4460f"
  draw: "#8b929a"
  last: "#e9c552"
  sq-l: "#eef0ea"
  sq-d: "#9fb4a5"
  pc-w: "#fbfbf8"
  pc-w-line: "#1d1e1b"
  pc-b: "#24262a"
  pc-b-line: "#0b0c0d"
  code-string: "#2f6b3c"
  code-constant: "#7b3a6c"
  code-deleted: "#a3302a"
  film: "#101216"
typography:
  display:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "clamp(2.8rem, 1.2rem + 5vw, 5.4rem)"
    fontWeight: 860
    lineHeight: 0.94
    letterSpacing: "-0.005em"
    fontVariation: "'wdth' 68"
  headline:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "clamp(2.6rem, 1.3rem + 5.2vw, 5.75rem)"
    fontWeight: 860
    lineHeight: 0.94
    letterSpacing: "-0.005em"
    fontVariation: "'wdth' 68"
  headline-record:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "clamp(2rem, 1.3rem + 2.2vw, 3.1rem)"
    fontWeight: 860
    lineHeight: 1.04
    letterSpacing: "-0.005em"
    fontVariation: "'wdth' 76"
  title:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "clamp(1.65rem, 1.3rem + 1.3vw, 2.4rem)"
    fontWeight: 800
    lineHeight: 1.04
    letterSpacing: "-0.005em"
    fontVariation: "'wdth' 74"
  title-sm:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "clamp(1.2rem, 1.1rem + 0.4vw, 1.4rem)"
    fontWeight: 760
    lineHeight: 1.15
    fontVariation: "'wdth' 84"
  body:
    fontFamily: "Source Serif 4 Variable, Georgia, Times New Roman, serif"
    fontSize: "1.125rem"
    fontWeight: 400
    lineHeight: 1.62
  lede:
    fontFamily: "Source Serif 4 Variable, Georgia, Times New Roman, serif"
    fontSize: "1.3rem"
    fontWeight: 400
    lineHeight: 1.5
  note:
    fontFamily: "Source Serif 4 Variable, Georgia, Times New Roman, serif"
    fontSize: "0.875rem"
    fontWeight: 400
    lineHeight: 1.5
  label:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "0.78rem"
    fontWeight: 650
    lineHeight: 1
    letterSpacing: "0.08em"
    fontVariation: "'wdth' 90"
  nav:
    fontFamily: "Archivo Variable, Arial Narrow, system-ui, sans-serif"
    fontSize: "0.875rem"
    fontWeight: 650
    lineHeight: 1
    letterSpacing: "0.07em"
    fontVariation: "'wdth' 88"
  data:
    fontFamily: "JetBrains Mono Variable, ui-monospace, Cascadia Mono, Menlo, monospace"
    fontSize: "0.875rem"
    fontWeight: 600
    lineHeight: 1.3
    fontFeature: "tnum"
  mark:
    fontFamily: "JetBrains Mono Variable, ui-monospace, Cascadia Mono, Menlo, monospace"
    fontSize: "0.68em"
    fontWeight: 600
    lineHeight: 1
rounded:
  none: "0px"
  focus: "2px"
  code: "3px"
spacing:
  s1: "0.25rem"
  s2: "0.5rem"
  s3: "0.75rem"
  s4: "1rem"
  s5: "1.5rem"
  s6: "2rem"
  s7: "3rem"
  s8: "4rem"
  s9: "6rem"
  measure: "40rem"
  sheet-w: "66rem"
  notes-w: "17rem"
  pad: "clamp(1.1rem, 0.6rem + 2.4vw, 3rem)"
  target: "2.75rem"
components:
  masthead-link:
    backgroundColor: "{colors.sheet}"
    textColor: "{colors.ink-2}"
    typography: "{typography.nav}"
    height: "2.75rem"
  masthead-link-current:
    textColor: "{colors.ink}"
  button-go:
    backgroundColor: "{colors.ink}"
    textColor: "{colors.sheet}"
    typography: "{typography.label}"
    rounded: "{rounded.none}"
    padding: "0 1.5rem"
    height: "2.75rem"
  button-jump:
    backgroundColor: "{colors.ink}"
    textColor: "{colors.sheet}"
    typography: "{typography.label}"
    rounded: "{rounded.none}"
    padding: "0 1rem"
    height: "2.75rem"
  figure-control:
    textColor: "{colors.ink}"
    rounded: "{rounded.none}"
    size: "2.75rem"
  figure-move:
    backgroundColor: "{colors.sheet}"
    textColor: "{colors.ink}"
    typography: "{typography.data}"
    rounded: "{rounded.none}"
    padding: "0 0.55rem"
    height: "2.25rem"
  figure-move-current:
    backgroundColor: "{colors.ink}"
    textColor: "{colors.sheet}"
  reference-mark:
    textColor: "{colors.rule}"
    typography: "{typography.mark}"
  margin-note:
    textColor: "{colors.ink-2}"
    typography: "{typography.note}"
  inline-code:
    backgroundColor: "{colors.sunk}"
    rounded: "{rounded.code}"
    padding: "0.04em 0.28em"
  glossary-slip:
    backgroundColor: "{colors.sheet}"
    textColor: "{colors.ink}"
    rounded: "{rounded.none}"
    padding: "1rem 3.5rem 1rem 1.5rem"
    width: "min(100% - 1.2rem, 34rem)"
---

# Design System: Horizon, The Record

The site's visual system (D57, chosen by the author on 2026-11-03 from three
rendered directions; the screenshots are in `docs/showcase/redesign/`),
recorded from the build as of R5 (2026-11-03). Product facts are in
`PRODUCT.md`; the home page's direction contract is in
`.impeccable/surfaces/src-pages-index-astro.md`. The code is the authority
for exact values: `src/styles/site.css` (tokens, frame, components),
`src/layouts/Base.astro`, `src/components/GameFigure.astro`. Motion,
breakpoints, the night values and component snippets that the frontmatter
can't hold are in `.impeccable/design.json`.

## Overview

**Creative North Star: "The Record"**

The site is the project's lab record: a measured experiment, written up,
where every claim carries a reference mark that leads to its evidence. Paper
and ink: graph paper in the margins, a plain reading sheet with a red margin
rule down its left edge, black ink, heavy condensed titles, a serif to read
in, and mono only for data and notation. Two engine inks, blue and orange,
and nothing else may use them.

It refuses the dev-tool dark landing page (stat strip, equal cards, terminal
costume) that the first version had. The clips keep the video's terminal
house style (D47); the site around them doesn't. Dark mode is the night copy:
the same sheet under a lamp, from the reader's system setting.

Motion is the record being handled, not decoration: a piece slides along its
recorded squares, a score bar eases to its value, the thing a link lands on
arrives brighter and settles. One authored moment per visit (the margin rule
drawing down the first page).

**Key Characteristics:**
- Graph paper in the margins only; the sheet is plain and never gridded.
- A 2 px red margin rule down the sheet; red is the annotation colour.
- Reference marks `[a]` in red mono, margin notes in the right margin.
- Rules (2 px and 4 px ink, 1 px hair) structure everything; no boxes, no cards.
- Square corners; flat paper; shadow only on what floats over the page.
- Every number comes from the record and links to it.

## Colors

Paper and ink, one annotation red, two engine inks, and a pale gold that
marks where the reader's eye should land. Every token has a night value;
nothing is hard-coded.

### Primary
- **Margin Red** (`--rule`; night #e4604e): the record's annotation colour.
  The margin rule, reference marks `[a]`, labels such as "Results",
  "Evidence", "Recording", link underlines (70% at rest, full on hover),
  chapter and figure numbers, the current page's underline in the running
  head, the breadcrumb separator, drawn chevrons, a cited source line's
  number. Never for body text.

### Secondary
- **HorizonNN Blue** (`--nn`; night #73a2f7) and **HorizonClassic Orange**
  (`--classic`; night #f0884a): the engines' inks. Used only to mean
  HorizonNN or HorizonClassic, always beside the name (never colour alone).
  Not for links, accents, categories, chart groups or selection.

### Tertiary
- **Last-Move Gold** (`--last`; night #d9b440): the board's last-move
  square, and the tint of anything a link lands on (an arrival starts at 60%
  and settles to its steady tint: 24% on a ledger row or decision heading,
  25% on a margin note or story evidence, 30% on a source line). Text
  selection uses it too, at 55%: blue and orange are only the engines'.
- **Code Green** (`--code-token-string`; night #9cc9a3) and **Code Plum**
  (`--code-token-constant`; night #d8a6cc): strings and numbers in code,
  the only hues code takes. Deleted lines a red (`--code-token-deleted`;
  night #f0907f).

### Neutral
- **Sheet** (`--sheet`; night #121614): the reading sheet, the running head,
  the footer, the rail's slip, the popovers.
- **Ground** (`--ground`; night #0d100e) with **Grid** (`--grid`; night
  #1a201c): the graph-paper margins, 24 px cells.
- **Sunk** (`--sunk`; night #0c0f0d): inline code, code blocks, a long move
  list's scroll box, the clip's placeholder slip.
- **Ink** (`--ink`; night #e5e8e2): text, rules, frames, the focus ring,
  pressed and current states (ink fill, sheet text).
- **Ink 2** (`--ink-2`; night #b0b8b0): secondary text, ledes, notes, table
  heads, chart bars by default.
- **Ink 3** (`--ink-3`; night #939c94): captions, counts, labels at rest.
  The faintest text allowed; AA on the sheet in both themes.
- **Hair** (`--hair`; night #29302b): rules between rows and list items.
- **Draw Grey** (`--draw`; night #6d756e): a diagnostic in a chart.
- **The board** (`--sq-l`, `--sq-d`, `--pc-w`, `--pc-w-line`, `--pc-b`,
  `--pc-b-line`; night #c4cdc3, #6e8875, #f6f6f1, #161715, #1d1f22,
  #060707): a pale and a sage square, white and black pieces with their
  outlines.
- **Film Dark** (#101216, both themes): the terminal's dark behind a clip,
  so a poster or a loading video never flashes the sheet.

### Named Rules
**The Engines' Ink Rule.** Blue means HorizonNN and orange means
HorizonClassic, beside the name, and nothing else is ever blue or orange.

**The Red Pen Rule.** Red annotates: rules, marks, numbers, labels,
underlines. It is never the colour of running text.

**The Arrival Rule.** What a link lands on arrives in the gold tint and
settles; the eye finds it by colour and two ink rules, never by a side stripe.

## Typography

**Display Font:** Archivo Variable (with Arial Narrow, system-ui)
**Body Font:** Source Serif 4 Variable (with Georgia, Times New Roman)
**Label/Mono Font:** JetBrains Mono Variable (with ui-monospace, Cascadia Mono, Menlo)

**Character:** A heavy, condensed grotesque for titles, figure heads, nav and
labels (760 to 860, `font-stretch` 68 to 90%) over a book serif set for long
reading; mono only where the text is data. All three are self-hosted, one
woff2 per face in `src/fonts/`, cut from the upstream variable fonts by
`scripts/subset-fonts.py` to Latin-1 plus the characters the site uses and
to the axis ranges the CSS uses (serif weight 400–700 and optical size
10–24; Archivo weight 400–900 and width 62–100%; mono weight 400–800). A
weight or width outside those ranges clamps to the nearest end, so a new
style that needs more must widen the range in the script first. The build's
`check-glyphs` step fails on a character no face has. The two first-screen
faces (Archivo, Source Serif roman) are preloaded in Base.

### Hierarchy
- **Display** (860, 68% wide, home title clamp up to 5.4rem, 0.94): the home
  h1 only, in capitals, max 9ch.
- **Headline** (860, 68%, `--t-h1` up to 5.75rem, 0.94): a chapter's or
  bank's h1, max 16ch in prose.
- **Headline, record** (860, 76%, clamp 2 to 3.1rem, 1.04, balanced, max
  24ch): the h1 of a page of the record (studies and the other rendered
  results files), whose titles are long. A source page's file name is its
  own size (clamp 2.2 to 4rem, breaking anywhere).
- **Title** (800, 74%, `--t-h2`, 1.04): section heads; bank sections; a
  standalone figure's title (72%).
- **Title, small** (760, 84%, `--t-h3`, 1.15): h3s, story and game titles
  (80%), chart titles, a chapter figure's title.
- **Body** (400, 1.125rem, 1.62, optical sizing on): running text at the
  measure (40rem). Stories' "Under the hood" and game entries at 1rem, 1.6.
- **Lede** (400, 1.3rem, 1.5, `--ink-2`): the paragraph under a title;
  1.12rem below 30rem.
- **Note** (400, 0.875rem, 1.5, `--ink-2`): margin notes, glossary
  definitions in the margin, captions.
- **Label** (650, 0.78rem, 0.07 to 0.08em tracking, uppercase, 90% wide):
  "Results", "Evidence", "Cited in", "Told in", table heads, the
  breadcrumb, counts lines, summaries. Labels name a thing beside or above
  data; they are never a kicker above a heading.
- **Nav** (650, 0.875rem, 0.07em, uppercase, 88%): the running head; 0.78rem
  and 0.05em below 44rem; below 25rem the items close up (gap `--s3`,
  0.03em, 80%) and below 21rem further (`--s2`, 0.01em, 74%), at the same
  size, so the nav fits a 320 px phone. The brand is 860 at 68%, 1.3rem.
  Breadcrumb links pad to a 28 px tap height without moving the line.
- **Data** (JetBrains Mono 600, 0.875rem, tabular): figure numbers, chapter
  and section numbers, the Fig. N legend line and meter values, move
  buttons, file names, paths, counts, reference marks (0.68em, superscript,
  in brackets).

Scale tokens: `--t-xs` 0.78rem, `--t-sm` 0.875rem, `--t-base` 1.125rem,
`--t-lg` 1.3rem, `--t-h3`, `--t-h2`, `--t-h1` fluid. Headings balance;
display line height 0.94 to 1.04; anything that can wrap to two lines gets
at least 1.3. Paragraphs and list items wrap `pretty`. Bold is 650.

### Named Rules
**The Mono Is Data Rule.** JetBrains Mono is for data, notation, reference
marks and code; never for headings, running text or decoration.

**The Unbroken Word Rule.** In running text (p, li, td, th, dd, blockquote,
figcaption) a word too long for its line (a bare URL, a path) breaks
(`overflow-wrap: break-word`) rather than widening the page. Headings never
split: a display word is set to fit.

**The Typographer's Quotes Rule.** Markdown-rendered text gets curly quotes
and apostrophes, as the chapters get from MDX; code, link targets and raw
HTML are left alone, and a ledger cell holding only `"` is a ditto mark and
stays straight. In tables, "± value" and "number unit" (ms, s, min, h, KB,
MB, GB) are joined by no-break spaces and never part.

## Layout

- **The frame:** a grid of `[gutter] [sheet ≤ 66rem] [notes ≤ 17rem]
  [gutter]`, gutters at least 0.6rem. The sheet pads `--s6 --pad --s9`
  (`--pad` fluid 1.1 to 3rem) and is a size container (`sheet`), so its
  components respond to its own width. Below 68rem the notes column folds
  away: margin notes follow the sheet, on the sheet, still with the red rule.
- **The running head** is sticky (3.25rem tall, 2 px ink rule under it):
  "Horizon · a record of two chess engines" and four items: Chapters,
  Stories, Games, Evidence (Play and Download join in G20/G21). Clips,
  Decisions and Method live in the footer. Below 44rem the subtitle hides.
- **Breadcrumb trail** at the top of the sheet (`trail` prop on Base),
  labels in uppercase Archivo, red slashes. A record page's last crumb is a
  file path, in mono in its own case. No eyebrow labels above headings
  anywhere.
- **Reading column:** `.prose` caps text at the measure (40rem); figures
  (charts, games, clips, boards, tables, code) may use the whole sheet.
  Figure-sized elements clear any margin note hanging over from above.
- **A page of the record** (R5): the h1 at record size, the first paragraph
  as a lede at the measure with a hairline under it (`--s5` below, then
  `--s6`), and its paragraphs, lists, quotes and section heads at the
  measure. Tables run the sheet's width.
- **Spacing:** a 4 px base (`--s1` 0.25rem to `--s9` 6rem). h2 opens `--s8`
  above, h3 `--s7`; stories, games and charts sit `--s7` apart; a
  chapter's close sits `--s9` below the text.
- **Container and media steps:** 68rem (notes fold; the rail becomes the
  jump button), 58rem (the home page's title and Fig. 1 stack), 55rem sheet
  (glossary definitions and story evidence go into the sheet's right
  margin), 52rem (a chapter figure goes side by side), 46rem sheet (wide
  tables scroll; the ledger stacks), 44rem (masthead compacts, footer one
  column; file rows stack at 44rem sheet), 40rem (a bank game stacks),
  30rem (meters stack, smaller lede). No horizontal page scroll at 390 px.
- **The phone's floating button** ("In this chapter" / "On this page"):
  fixed bottom right, inside the safe area; the footer keeps 4.5rem of room
  for it so it never covers the last line.

## Elevation & Depth

Flat paper. Depth comes from rules, not shadows: a 2 px ink rule under the
running head and over the footer, entries and the rail; a 4 px ink rule over
a bank section; 1 px hair between rows. The sheet sits on the graph paper by
contrast alone. Only things that float over the page cast a shadow, soft and
diffuse, never a hard offset.

### Shadow Vocabulary
- **Slip** (`box-shadow: 0 10px 28px -6px rgb(0 0 0 / 0.28)`): a glossary
  definition opened as a popover at the foot of the window.
- **Sheet from below** (`box-shadow: 0 -12px 30px -8px rgb(0 0 0 / 0.3)`):
  the phone's jump sheet, over a 25% black backdrop.
- **Floating button** (`box-shadow: 0 6px 16px -4px rgb(0 0 0 / 0.35)`): the
  phone's "In this chapter" / "On this page" button.

### Named Rules
**The Paper Rule.** Nothing on the sheet is lifted. If it isn't floating
over the page, it has no shadow; it has a rule.

## Shapes

Square. Boxes, buttons, frames, meters and the board have square corners;
the only radii are 3 px on inline code, 2 px on the focus ring, and the
data marks in a chart (bars with 3 px corners, dot plots as round dots
ringed in the sheet colour). Form comes
from ink lines: the board's 2 px ink frame, a clip's 2 px ink film frame,
the meters' 1 px `--ink-3` bar with a 1 px ink zero line, the long move
list's 1 px hair box on `--sunk`, a dashed `--ink-3` slip for a clip not yet
encoded. Chevrons and close crosses are drawn from 2 px strokes; control
icons are drawn SVG, never glyphs.

## Components

### Buttons
- **Shape:** square (0), at least 44 px tall (2.75rem) for nav and controls.
- **Go:** ink fill, sheet text, label type, `0 1.5rem` (a chapter's close
  "next chapter" link). Presses to 0.96 (120 ms).
- **Figure controls:** first, back, play, forward, last: 2.75rem squares,
  1 px hair border, ink drawn SVG icons (1.1rem, 2 px stroke). Hover (fine
  pointers only): ink border on `--sunk`. Pressed 0.96.
- **Move buttons:** mono, sheet background, hair border; the current move
  ink-filled; book moves in `--ink-3`.
- **Focus:** a 2 px ink outline at 3 px offset everywhere.

### Navigation
- **Running head:** uppercase Archivo in `--ink-2`, ink on hover; the
  current page in ink with a 3 px red underline sitting on the head's rule.
- **Rail** (chapters, Stories, Games, Decisions, Method, Evidence and the
  record's pages): a sticky contents list in the notes column on a
  sheet-coloured slip under a 2 px ink rule. Sections in uppercase Archivo,
  stories and figures in serif with their figure numbers. Every numbered
  figure is listed, so the numbers never skip: games and charts by title, a
  clip as "Recording: name", a position by its caption's first sentence.
  The current place
  is in ink, 600, marked by a small red square that scales from 0.4 with its
  opacity (200 ms).
- **Jump sheet:** below 68rem the floating ink button opens the same list as
  a bottom sheet (2 px ink rule, 1rem rows). It rises in 280 ms and leaves the
  way it came, quicker (200 ms).
- **Contents:** the chapter list as a ruled two-column table of contents, red
  mono numbers, Archivo titles that underline red on hover. Bank pages use
  the same form (`.page-contents`) with a wider number column for ranges
  such as G.1–6.
- **Footer:** a 2 px ink rule, the record line, Clips, Decisions, Method,
  and the colophon with the commit in mono.

### Reference marks and margin notes (signature)
`<a class="ref" href="#note-x">x</a>` renders `[x]` in red mono superscript
(its brackets are `::before`/`::after`; padding with matching negative
margins gives it a 28 by 26 px tap area without moving the line);
the note is an `<li id="note-x">` in an `<ol class="notes">` placed in Base's
`notes` slot, its mark in red mono, separated by hair rules. A note says what
was measured and links to the evidence. A note arrived at by link arrives.

### Fig. N: the GameFigure (signature)
A recorded game the reader steps through, only recorded data (no chess logic
in the site, D5).
- **Title line:** "Fig. 9.3" opens the title inline, in red mono at the
  label size (no label above the heading). Then the byline in Archivo: White
  and Black named in their engine inks, the result, "game N" and the
  conditions.
- **Board:** 2 px ink frame, last move in gold. The controls keep their room
  before the figure starts (`:root.js`), so nothing shifts.
- **Judgement:** under a 2 px ink rule, the legend line in mono, "move ·
  mover · depth N" (the recorded depth; "from the opening book" for book
  moves), then two meters: White and Black, each engine's latest recorded
  score as a centred bar (above zero White, below Black; ±3 pawns full scale,
  mate fills), its value in mono that never wraps. Both sides fill in
  `--ink-2`: the side ahead is the direction and the value, so nothing
  swaps meaning at night (R4 filled Black in `--ink`, near-white in dark). On a phone (below 30rem) a
  meter puts the engine name over a full-width bar. A key line in `--ink-3`
  explains the bars.
- **Order:** on the home page the judgement follows the board directly. In a
  chapter, from 52rem: board, judgement and moves on the left (21rem), the
  full games.md entry on the right; narrower: title, board, judgement, moves,
  then the entry. Long move lists scroll in a sunk box (15rem).
- **Motion:** a step slides the moved piece 240 ms on `--ease-move`; a new
  step finishes the slide in flight first, so stepping is interruptible; a
  held arrow key steps without sliding. Score bars ease 240 ms. Arrow keys
  step.
- Figures start (and fetch long records) when the reader comes near.

### Story
An entry under a 2 px ink rule: the title, the hook, "Under the hood" as a
`<details>` (closed everywhere, remembered per session, open without JS)
with a drawn red chevron that turns, and "Evidence" in red with its links.
In a chapter, from a 55rem sheet, the story is two columns: the text at the
measure, and beside it the evidence (mark, label, links) and any
definitions; the hook ends with the mark. Narrow, the evidence stays at the
foot. Outside the chapters, "Told in chapter 7 Fig. 7.3" in uppercase
Archivo links to its place there.

### Game, Position, Chart, Clip
- **Game** (banks): board and entry side by side under a 1 px ink rule;
  stacked below 40rem. On the Games page every entry is a Fig. G.n in the
  chapter form; the file legend folds into "How to read a game here".
- **Figure numbers:** Fig. 9.1 per chapter in reading order for charts,
  games, clips and positions; a game's clip sits inside its figure as
  "Footage" and takes no number.
- **Chart:** under a 1 px ink rule; bars `--ink-2` by default, `--ink` for
  the headline, `--draw` for a diagnostic; blue or orange only for one
  engine's own measurement. Below a 40rem sheet a chart is drawn as rows,
  not the svg: label (serif) and value (mono) on one line over a full-width
  track with the bar or dot, its 95% interval and the zero line, on the
  same scale. The svg keeps the accessible text; the table view ("The
  numbers, and where each comes from") is unchanged.
- **Clip:** a plate. "Recording" (or "Footage") in red, the name in mono,
  length and date right; the film in a 16:9, 2 px ink frame on Film Dark
  with its last frame as poster (set as the clip nears the viewport, so a
  page of clips fetches only the stills in reach; the player's own chrome
  over it), or, for a row with no master, a dashed slip that links the
  source cast, never an empty 16:9 frame. On the Clips page it
  adds the command filmed and "Told in".

### Glossary terms
The first use of a term in a chapter is a button set as the word with a
dotted red underline (solid on hover). Its definition is a margin note when
the sheet is at least 55rem wide, floated into the sheet's right margin
beside its paragraph; otherwise a popover slip at the foot of the window (2
px ink frame, a red uppercase term, a drawn close cross). In a game's entry
it is always the slip. A definition pointed at from its word flashes the
gold once (1.2 s).

### Chapter page
A title block (h1, lede, a ruled line of counts: chapter n of 10, stories,
games, figures); the prose; a close under a 2 px ink rule that opens the
next chapter (its number in red mono, title, blurb, the Go button). Reading
progress: 4 px of ink drawn down the red margin rule from the top of the
window by a scroll timeline (a script where unsupported).

### Banks (Stories, Games, Clips, Decisions)
A title block like a chapter's; the page contents list; sections under a 4 px
ink rule with the red mono number inline before the h2 text. Every entry
keeps its stories.md / games.md slug as its anchor.
- **Decisions:** grouped by theme, each entry under a 2 px ink rule: the
  number in red mono, the title in Archivo, a date and status line with
  small-caps labels and ordinary-case values, the body, "Cited in". An entry
  arrived at by link has its heading tinted.

### Tables from the record
Each in a `.table-wrap`: a 2 px ink rule under the head, hair between rows,
tabular figures. Wide enough, the head sticks under the running head. Below a
46rem sheet, a table of five or more columns scrolls sideways (46rem minimum,
notes column at least 19rem, an "N columns · scroll sideways" line above,
shades at the edges); a head can't stick inside a scroller, so it doesn't.
A table with an empty first header cell gets row headers.
- **The ledger** (`.pin`): "row 85" anywhere links to `#row-85`. Below a 46rem
  sheet each row stacks as a record: `#` in the margin, the match and its Elo
  on the first line, kind, games, verdict and time as labelled values, the
  notes at full width; the table head is for screen readers only. An arrived
  row: its number red and bold, a 1 px ink rule above and below, the gold
  tint; no side stripe. It lands below the pinned head.

### Cited in, Evidence, Source pages, 404
- **Cited in:** an uppercase Archivo label, then the places that link here,
  separated by middots (rows and decisions in mono); folds after six ("and N
  more"); each link at least 24 px tall. On a file row the label is for
  screen readers until the row stacks.
- **Evidence (the appendix):** a title block, a contents list, three ruled
  lists: the record (ledger, timeline, datasets, commit map, each with its
  README description and count); the studies, numbered A.1 onward in the
  order the work happened; the raw files grouped by phase under a 2 px ink
  rule (red mono phase, title, count and size), each row with the name in
  mono, the type in small caps, the size and its citations, stacking below a
  44rem sheet. Then the README's rules for keeping the record.
- **Source pages:** the path in mono (folders in `--ink-3`), the file name as
  the h1, a ruled meta line (language, lines, commit), "Cited in", then the
  code with numbers in a ruled gutter. A line the site cites has its number in
  red with a 2 px red gutter rule; a line arrived at by link is tinted.
  Code colours: Shiki's css-variables theme; plain text and functions ink,
  keywords ink at 650, comments `--ink-3` italic, strings green, numbers
  plum, punctuation `--ink-2`.
- **404:** "No entry at this address", the address in mono, the nearest
  entries as a ruled list with marks [a] to [e] (edit distance against
  `dist/site-index.json`), then the chapter contents.

### Board
`site/src/board/` themed by CSS classes (`sq-l`, `sq-d`, `pw`, `pb`, `co-l`,
`co-d`, `last`). One light rect, one path for the 32 dark squares, pieces as
`<use href="#hz-p">` of the six outlines Base draws once per page, click
targets only when it takes moves: about 4.5 KB.

### Motion
- **The margin rule** draws down the sheet (900 ms, `--ease-out`, a
  pseudo-element so content is never hidden) only on a visit's first page
  (sessionStorage "ruled").
- **Arrivals:** anything a link lands on (ledger row, margin note, story
  evidence, decision heading, cited source line) animates `arrive`: from 60%
  gold to its steady tint, 1.2 s, `--ease-out`.
- **Fig. N:** piece slide 240 ms `--ease-move`, interruptible; held keys
  step without sliding; bars 240 ms.
- **Slips and sheets:** a definition slip rises 0.75rem and fades in
  (opacity 200 ms, rise 240 ms); the jump sheet 280 ms in, 200 ms out; the
  rail's square 200 ms; chevrons turn 200 ms; link underlines and colour
  160 ms; presses to 0.96 in 120 ms.
- Hover effects only on hover-capable fine pointers.
- **Reduced motion:** nothing moves, turns or grows. Colour changes (160 ms),
  arrivals and the glossary flash (1.2 s), and the slips' and sheet's fades
  (160 ms, in place) stay; press scale is off; reading progress still tracks
  the scroll.

## Do's and Don'ts

### Do:
- **Do** take every number and word from the record (stories.md, games.md,
  recordings.md, docs/results/). The site adds no claims.
- **Do** redraw recorded positions only; no chess logic in the site (D5).
- **Do** keep AA contrast in both themes; `--ink-3` is the faintest text.
- **Do** keep focus visible: 2 px ink outline, 3 px offset.
- **Do** make nav and controls at least 44 px (2.75rem); short stacked links
  at least 24 px.
- **Do** give every claim a reference mark `[x]` and a margin note that
  links to its evidence.
- **Do** keep the graph paper in the margins only. It is deliberate:
  impeccable's detector flags it as an advisory (`codex-grid-background`),
  and it stays.
- **Do** mark an arrival with the gold tint and ink rules.

### Don't:
- **Don't** put kickers or eyebrow labels above headings; a figure number
  sits inline in the title, a bank number inline before the h2 text.
- **Don't** build card grids; lists are ruled.
- **Don't** put a coloured side stripe on a box, row or callout. The sheet's
  red margin rule and the source gutter's rule are the record's own lines,
  not stripes.
- **Don't** use blue or orange for anything but the engine they name, and
  never as colour alone.
- **Don't** use gradient text, glass, or monospace as decoration.
- **Don't** set running text in red or mono.
- **Don't** put a grid under text, or a shadow on anything that isn't
  floating over the page.
- **Don't** show an empty 16:9 frame for a clip that isn't encoded yet.
