# The site redesign: before and after

Material for the site's own story (the author asked for the redesign to be
kept as one). Decision: D57. Design record: `site/DESIGN.md`.

## The story, in three layers

**The hook.** The first version of this site looked like every developer
tool on the internet: a dark terminal screen, monospace headings, four big
numbers, a grid of cards. It was a chess site, and the home page had no
chessboard on it. The biggest thing on the page was an empty video frame.
The redesign turned it into what the project actually is: a lab record. It
has graph paper in the margins and a red margin rule. Every number carries
a reference mark you can follow to the measurement. The home page opens on
a real game you can step through, showing both engines' judgement move by
move. In the eight-move fool's mate on the front page, the handcrafted
engine scores its pawn grab at +0.62. One move later the net has found
mate.

**Under the hood.**
- **The critique.** Impeccable's critique scored the first version 19/36
  on Nielsen's heuristics (heuristic 5 n/a). It ran as two isolated
  agents: a design review, and a detector with a Playwright pass.
  Mechanical findings:
  - the faintest text was 3.6 to 3.9:1 in both themes;
  - there was no visible focus style;
  - chapter pages jumped from h1 to h3;
  - `/games/` scrolled sideways at 390 px. The board's 360 px inline width
    was overridden only by CSS that shipped with a different component.
- **Three directions.** Each was built as a mockup from real site content
  and shown to the author: A, The Record; B, two inks (a chess book printed
  in Classic orange and NN blue); C, the house style raised. The author
  chose A.
- **The home figure.**
  - It reads the replay page's embedded record for game 352: per ply the
    uci squares, the FEN after the move, the mover and its score.
  - The moves are labelled with the SAN that games.md writes by hand.
  - Stepping redraws the recorded position. A single step first slides the
    piece from the recorded from-square to the to-square, so the site
    still knows no rules (D5).
- **Lighthouse after** (Edge, simulated mobile): home and chapter 9 score
  98 performance, 100 accessibility, 100 best practices and 100 SEO, with
  CLS 0. Preloading the two first-screen fonts took mobile performance
  from 93 / 89 to 98.

**Evidence.**
- Screenshots in this folder.
- The critique snapshot: `site/.impeccable/critique/2026-11-03T07-58-46Z__src-pages-index-astro.md`.
- Lighthouse summaries: `docs/results/raw/site-r1-lighthouse.txt`.
- The commit: `feat(site): the Record, foundations and home page`.

## The files

| folder | what |
|---|---|
| `before/` | G17's site (commit `386d0cf`): home in dark, home in light, home at phone width, chapter 9, the top of the Games page |
| `directions/` | the three mockups shown to the author, at desktop (1440 px) and phone (390 px) width |
| `after/` | R1's site: home first screen and full page, light and dark; chapter 9; Fig. 1 stepped to 6.axb6 and 6…Bh4+ in both themes |

**A correction to the mockups.** Directions A and B show game 820's moves.
They were typed by hand for the mockups, and two of them are wrong:
6…Kxf5 should be 6…Bxf5, and 9.Rh3+ should be 9.Bh3+ (games.md has it
right). The mockups were only for choosing a look. The built site reads
every move from games.md and the game record.

Screenshots were taken with Playwright driving the installed Edge, then
converted to WebP. The tallest full-page shots are cut at their top
8,000 to 12,000 px.
