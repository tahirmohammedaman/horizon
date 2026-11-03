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

- **R2, the chapters** (2026-11-03). The author chose a glossary and a
  step-through figure for every chapter game.
  - **Where a fan meets a word.** 14 terms (`docs/showcase/glossary.md`).
    A planner reads each chapter's source in reading order and finds the
    first place each term appears: the chapter's prose, a story's hook or
    a game's entry. Only that use opens a definition. It sits in the
    sheet's own right margin when the sheet is at least 55rem wide, and
    otherwise opens from the word as a slip at the foot of the window. A
    check confirmed all 55 first uses across the ten chapters are marked
    once, with one note each.
  - **A plugin that silently did nothing.** The first version marked prose
    terms with a rehype plugin. Astro 7's default MDX processor
    ("satteri") doesn't run rehype plugins: it logged a warning and built
    without them. Switching processors needed a new dependency, so the
    prose goes through MDX's `p` and `li` component overrides instead.
    Each paragraph finds its own terms by a fingerprint of its first 80
    letters and digits, which reads the same from markdown and from HTML.
  - **A bug the screenshots caught.** The planner dropped blank lines, so
    a chapter's paragraphs ran together into one block, and terms in
    second paragraphs (gen0 and Stockfish in chapter 6) weren't marked.
  - **Figures.** Charts, games, clips and positions are numbered per
    chapter (Fig. 9.1). The 17 chapter games with a record step through
    like Fig. 1. The three longest (395 to 410 plies of self-play) fetch
    a 7 to 8 KB gzipped record when the reader comes near. Chart bars now
    use blue and orange only for an engine's own rows.
  - **Lighthouse** (simulated mobile, one run each): home 97, chapter 9
    96, chapter 2 93, chapter 7 89 performance. Accessibility, best
    practices and SEO are 100 on all four, with CLS 0. Most of the bytes
    are the four self-hosted fonts (about 375 KB).

- **R3, the reference pages** (2026-11-03). The author kept the Games page
  in games.md's own sections, by match, and chose a 404 page that guesses
  what you meant.
  - **A board was 21 KB, most of it repetition.** A static board drew
    64 squares as 64 rects, 64 invisible click targets that nothing could
    click, and each piece's full outline once per square it stood on. Now
    the squares are one rect and one path, the six outlines are drawn
    once per page and placed with `<use>`, and click targets exist only on
    a board that takes moves. A board on the Games page went from 20,984
    to 4,512 bytes on average (19 boards). Chapter 7's page fell from 340
    to 200 KB, and the home page from 49 to 28 KB.
  - **Smaller, and also bigger.** The Games page fell from 438 to 290 KB,
    but grew from 26.6 to 43.8 KB gzipped. It now carries 17 game records
    to step through, and their move buttons. The 19 copies of the same
    board SVG had compressed very well. Lighthouse mobile performance
    stayed at 89, because about 384 KB of fonts hold its LCP at 3.3 s. The
    layout shift went from 0.081 to 0: figures now start only when the
    reader comes near, and their controls keep their room until then.
  - **The video that was 9.6 pixels wide.** The new clip frame was tested
    with one clip encoded for the web. The poster never showed: in the
    browser the `<video>` measured 9.59 px wide inside a 968 px frame.
    The frame's class was `frame`, which is also the class of the page's
    own four-column layout grid. The clip had become a copy of the page's
    grid, and the video sat in its first, gutter column. Renamed `film`;
    the poster appeared.
  - **A 404 that reads the address.** A script written after the build
    lists every page and evidence file, 406 entries in 30 KB. A broken
    address is matched against them by edit distance, over the whole path
    and over its last part alone. `/evidence/results/raw/g13-anchr.txt`
    offers the g13 anchor log, script and rating files. `/storeis/`
    offers All stories.
  - **Lighthouse** (one run each, simulated mobile): Clips 98, home 97,
    404 97, chapter 9 97, Stories 91, chapter 7 90, Games 89 performance.
    Accessibility, best practices and SEO are 100 on every page type, with
    CLS 0.

- **R4, the record's own pages** (2026-11-03). The author chose an
  Evidence page that reads like a paper's appendix, links that land on
  the ledger row, and decisions grouped by theme.
  - **"Row 85" now means a place.** The stories, studies and decisions
    cite ledger rows in many shapes: "rows 74–80, 58", "rows 63–64 and
    67–69", "rows 47/48/58". Every number in them is now a link to that
    row of the ledger. The row arrives tinted, with a red mark, under the
    table's pinned header: 323 row links on 25 pages. Before the pattern
    was trusted, all 175 distinct references were read in context; none
    meant anything but a ledger row. The link check fails the build on a
    row that doesn't exist (tested with row 99).
  - **Every file knows who cites it.** A build step indexes every link
    on the site, so each of the 303 evidence files lists the stories,
    games, chapters, ledger rows and studies that point at it. 191 are
    cited somewhere. On the Decisions page, 35 of the 36 entries list
    theirs.
  - **The path that got through.** The site promises that local paths
    are replaced in everything it publishes. The Clips page still showed
    a Windows home folder (`C:\Users\…\Videos\…`). The redaction and the
    final leak check both matched only forward slashes, and Windows
    writes backslashes. Both now match either slash; the widened check
    failed the old build before the redaction was fixed.
  - **A check that wasn't checking.** The link check skipped `#fragment`
    links into every study page. The exemption was meant for the replay
    pages, which resolve `#game-N` in a script. It now checks every built
    page, and a test with a bad fragment fails it.
  - **Lighthouse** (one run each, simulated mobile): Evidence, Clips and
    source 98, home 97, Method 96, study 93, ledger 88, Decisions 86
    performance. Accessibility, best practices and SEO are 100 on all of
    them. The first run found three problems, all fixed: stacked 18 px
    "Cited in" links (now 24 px and spaced), two decision tables whose
    cells had no headers, and code drawn at 10.75 px.

**Evidence.**
- Screenshots in this folder.
- R4: `docs/results/raw/site-r4-lighthouse.txt`; the commit
  `feat(site): the record's own pages: rows, appendix, decisions, source (R4)`
  and the accessibility fixes after it.
- R2: `docs/results/raw/site-r2-lighthouse.txt`; the commit
  `feat(site): chapters as the reading page (R2)`.
- R3: `docs/results/raw/site-r3-lighthouse.txt` (page sizes before and
  after are in its notes); the commit
  `feat(site): stories, games, clips and a 404 in the Record (R3)`.
- The critique snapshot: `site/.impeccable/critique/2026-11-03T07-58-46Z__src-pages-index-astro.md`.
- Lighthouse summaries: `docs/results/raw/site-r1-lighthouse.txt`.
- The commit: `feat(site): the Record, foundations and home page`.

## The files

| folder | what |
|---|---|
| `before/` | G17's site (commit `386d0cf`): home in dark, home in light, home at phone width, chapter 9, the top of the Games page |
| `directions/` | the three mockups shown to the author, at desktop (1440 px) and phone (390 px) width |
| `after/` | R1's site: home first screen and full page, light and dark; chapter 9; Fig. 1 stepped to 6.axb6 and 6…Bh4+ in both themes |
| `before/r2-*` | the chapters before R2 (commit `c74800d`): chapters 2, 6 and 9, desktop and phone, light |
| `after/r2-*` | R2's chapters: 2, 6 and 9 at desktop and phone width in both themes; chapter 9 full page; the phone jump menu and a term's note; a margin note; Fig. 7 figures for a two-game entry and a 395-ply game |
| `before/r3-*` | the reference pages before R3 (commit `5748cd9`): Stories, Games (top, an entry, phone) and Clips at desktop width, and a broken address (Astro preview's own fallback; the site had no 404 page) |
| `after/r3-*` | R3's pages: Stories, Games, Clips and the 404 at desktop and phone width in both themes; a story with its "Told in"; Fig. G.1; the Games page in full; a chapter's clips; `r3-clip-film-test-*`, the film frame with one clip encoded for the test (the media was removed again; G22 encodes the real ones) |
| `before/r4-*` | the record's pages before R4 (commit `024d4cd`, taken from a dev server, whose toolbar shows at the foot): Evidence (top and full), the ledger (top, at row 85, phone), Decisions (desktop, phone), Method, a study, the Clips page's code block in dark |
| `after/r4-*` | R4's pages: Evidence (top in both themes, phone, the studies, the G14 files at desktop and phone width); the ledger at row 58 in both themes and at row 85 on a phone in both themes; Decisions (top, D44 arrived at, phone, D26's table on a phone in dark); Method; a source page at its cited line 87, in dark and on a phone; the Clips code block in dark |

**A correction to the mockups.** Directions A and B show game 820's moves.
They were typed by hand for the mockups, and two of them are wrong:
6…Kxf5 should be 6…Bxf5, and 9.Rh3+ should be 9.Bh3+ (games.md has it
right). The mockups were only for choosing a look. The built site reads
every move from games.md and the game record.

Screenshots were taken with Playwright driving the installed Edge, then
converted to WebP. The tallest full-page shots are cut at their top
8,000 to 12,000 px.
