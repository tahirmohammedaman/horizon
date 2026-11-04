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

- **R5, motion, polish and the finish review** (2026-11-03). This was
  mostly the designer's work. The author made one call: the redesign's
  own story stays here, off the site.
  - **The board that went back in time.** Fig. 1 slides a piece when you
    take a single step. The slide scheduled its own redraw for 400 ms
    later, and nothing cancelled it. Step once, then jump to the last move
    inside those 400 ms, and the board showed the position after the
    first move under the caption of the mate. This was reproduced in Edge
    before the fix. Now a new step finishes the slide in flight first.
    A held arrow key steps without sliding at all.
  - **Arrivals.** Anything a link lands on (a ledger row, a margin note, a
    decision, a cited line of source) arrives bright and settles to its
    tint over 1.2 s. With reduced motion on, that colour change stays.
    Only movement goes: the old rule had switched off every transition,
    the arrivals included.
  - **The finish review.** A fresh reviewer agent judged the build against
    the direction contract. Its first verdict was "not ready to judge": one
    of the screenshots it was given had a sticky header stitched into the
    middle of a figure. With the screenshots retaken, it said "ship after
    fixes" and listed eight:
    - Fig. 1's score legend sat at y 885 of a 900 px window, so stepping
      changed a score nobody could see. It now follows the board.
    - "Fig. 1" was a label above the heading. It now opens the title line.
    - Text selection was the net's blue. It now uses the last-move tint.
    - On a phone the ledger cut off its Elo column. Each row is now a
      record.
    - The arrived row had a red side stripe. It now has ink rules above
      and below.
    - Study pages had a three-line display title over a full-width lede.
      The title is smaller and balanced, and the lede sits at the measure.
    - Values wrapped mid-number ("+552.1 ± / 46.0"). They now stay whole.
    - One finding was withdrawn: the floating button covering text as the
      page scrolls.

    Its check found one regression of the fixes: "Fig. 9.3" at 8 px on a
    phone. That was fixed too.
  - **Depth 245.** The legend now shows each move's recorded search
    depth. In game 352, once the engines see the mate, the depths jump
    from 12 to 82, 84, 245 and 142 on a 5,000-node budget. That is the
    record, from before the mate-stop fix (D55), so it stays as recorded.
  - **The critique again.** Two isolated agents, scoped as in R1 (home
    and chapter 9), scored the site **26/36, up from 19/36**. The jumps
    were in consistency, recognition, error recovery and help. They found:
    - Fig. 9.1 on a phone: its eight bars ran off the edge of a sideways
      scroll and looked the same length. Charts now draw as rows on a
      narrow sheet.
    - At night the score meters swapped meaning. They now use the
      pieces' colours.
    - The running head pushed every page 6 px sideways on a 375 px phone,
      and 60 px at 320. It now fits.
    - The 20 × 14 px reference marks now tap at 28 × 26 px.
    - Rail numbers skipped clips. Every numbered figure is now listed.
    - Open, and the author's call: the home page's first screen speaks
      to the engineer (ratings before a board on a phone), and the
      step-through opens on ten book moves.
  - **Quotes.** Text from the record now gets curly quotes, as the
    chapters did: 285 opening double quotes and 285 closing on the built
    site. The rule had to learn two things the hard way. A quote right
    after a code span closes ("`bestmove`" then a quote). And a ledger
    cell holding only " is a ditto mark, so it stays straight.
  - **Fonts.** Fonts are 254 to 434 KB of every page. Subsetting them is
    the obvious lever, but it needs a new tool. Adobe's own licence for
    Source Serif also reserves the name "Source" for modified versions.
    That was left for the author (D57). They said to go ahead the same
    day; see the next item.
  - **Lighthouse** (one run each, simulated mobile, 14 page types):
    - Clips, Evidence and source 98; home and Chapters 97; chapter 9 96;
      Method 95.
    - Study and chapter 2 92; Stories 91; chapter 7 89; Games and the
      ledger 88; Decisions 86.
    - Accessibility, best practices and SEO 100 on every page, CLS at most
      0.021.
    - Performance is where R4 left it. The fonts set the slow pages' LCP
      (3.2 to 3.6 s).
- **Fonts, cut down (right after R5).** The fonts were 254 to 441 KB of
  every page, and they set the slow pages' LCP.
  - **What was surprising.** Cutting characters saved nothing:
    fontsource's latin files were already a subset. The weight was in the
    variable axes. Source Serif carries weights 200 to 900 and optical
    sizes 8 to 60, and the site uses weights 400 to 650 at 12.5 to 21 px.
    Trimming the axes to what the CSS asks for (measured on every page)
    took the serif from 122 to 79 KB and Archivo from 90 to 61 KB.
  - **What it cost.** Narrowing an axis makes fontTools re-solve its
    deltas, with rounding: a line of serif text came out 11 units in about
    17,000 narrower. That's invisible, but it moves the odd line break.
  - **A fix by accident.** "≈", "→", "≤" and "≥" weren't in the old
    fonts at all, so a system font drew them in the middle of Archivo and
    Source Serif. Now they're in the page's own faces. The home page's
    "≈3198" got narrower. A single θ or λ used to fetch a whole Greek
    font file (49 KB for the serif); now a few Greek letters sit in each
    file.
  - **A guard.** A build step now fails if a page shows a character no
    face has.
  - **Lighthouse** (simulated mobile): 94 to 99 on every page type, up
    from 86 to 98. Decisions went from 86 to 96 (LCP 3.6 to 2.6 s), the
    ledger from 88 to 95.

**Evidence.**
- R5: the commits from `c1f6a8e` (motion) to
  `fix(site): the nav fits a 320 px phone…`; the critique snapshot
  `site/.impeccable/critique/2026-11-03T13-54-07Z__src-pages-index-astro.md`;
  `docs/results/raw/site-r5-lighthouse.txt`.
- Fonts: `docs/results/raw/site-fonts.txt` (usage, sizes, old-vs-new
  pixels, Lighthouse); `site/scripts/subset-fonts.py`.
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
| `before/r5-*`, `after/r5-*` | the same views before R5 (commit `93d42eb`, built in a worktree and served statically) and after: home at 1440 px in light, and in dark stepped to 6.axb6; the ledger at row 85 on a phone and on a desktop; the comparison study; chapter 9's Fig. 9.1 chart, its game figure's meters and its jump sheet on a phone; Games at 375 px (the nav); Evidence's sections in dark |
| `after/r4-*` | R4's pages: Evidence (top in both themes, phone, the studies, the G14 files at desktop and phone width); the ledger at row 58 in both themes and at row 85 on a phone in both themes; Decisions (top, D44 arrived at, phone, D26's table on a phone in dark); Method; a source page at its cited line 87, in dark and on a phone; the Clips code block in dark |
| `before/r6-*`, `after/r6-*` | the clips before R6 (commit `24307f8`, each a slip with its source cast) and after, encoded and playable with the last frame as the poster: the Clips page (top, the `g16b-mate-that-was` plate, a phone at `g13-sprt-live`), chapter 7's first clips at desktop and phone width, chapter 10's first clip in dark |

**A correction to the mockups.** Directions A and B show game 820's moves.
They were typed by hand for the mockups, and two of them are wrong:
6…Kxf5 should be 6…Bxf5, and 9.Rh3+ should be 9.Bh3+ (games.md has it
right). The mockups were only for choosing a look. The built site reads
every move from games.md and the game record.

Screenshots were taken with Playwright driving the installed Edge, then
converted to WebP. The tallest full-page shots are cut at their top
8,000 to 12,000 px.
