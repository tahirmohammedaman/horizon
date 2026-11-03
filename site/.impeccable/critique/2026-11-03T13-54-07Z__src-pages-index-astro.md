---
target: the showcase site home and chapter (R5)
total_score: 26
max_score: 36
na_heuristics: 5
p0_count: 0
p1_count: 2
target_identity: "file:C:\\Users\\tahir\\projects\\horizon\\site\\src\\pages\\index.astro"
target_fingerprint: "sha256:32124ffb80b88c23f9bbd2a4ac3bc23aad1044a9800ab937fc1957c7fc80da96"
target_path: "C:\\Users\\tahir\\projects\\horizon\\site\\src\\pages\\index.astro"
timestamp: 2026-11-03T13-54-07Z
slug: src-pages-index-astro
---
Method: dual-agent (A: design review · B: detector + Playwright evidence), two isolated sub-agents, against the R5 build at localhost:4322 (home and chapter 9, as R1's run; B also the ledger and Games).

Design health 26/36 (72%, Good; heuristic 5 n/a, no inputs). R1: 19/36.

| # | Heuristic | Score | Key issue |
|---|---|---|---|
| 1 | Visibility of system status | 3 | Fig. 1 opens on the final position with no cue it steps; on a phone a reference mark jumps ~3,500 px with no way back |
| 2 | Match system / real world | 2 | Chapters gloss their terms; the home page's first screen does not (CCRL Blitz, Elo, "1.04× fewer positions", 5,000 nodes, depth 142) |
| 3 | User control and freedom | 3 | Home notes [a]–[c] have no return link |
| 4 | Consistency and standards | 3 | Rail skipped clip numbers (9.2); meters swapped ink at night (both fixed in R5) |
| 5 | Error prevention | n/a | No inputs or destructive actions |
| 6 | Recognition rather than recall | 3 | Arrow-key stepping not announced |
| 7 | Flexibility and efficiency | 3 | Skip link, arrow keys, any-move buttons, jump menu |
| 8 | Aesthetic and minimalist design | 3 | Home score bar repeats 95.8%; chapter opening runs three text streams on desktop |
| 9 | Error recovery | 3 | The 404 guesses well; a figure whose record fails degrades silently |
| 10 | Help and documentation | 3 | Glosses at the moment of need in chapters; none on home |

Specificity: authored, not interchangeable. The Record holds on both pages; the reference marks are the product's positioning made visible. Generic slips: the ten-chapter grid, the 4-up "open it anywhere" row, stock media controls.

Detector (B): codex-grid-background on every page (intended); em-dash-overuse on the ledger (its empty-cell dashes, record text); undersized "Fig." in figure headings at 8–9.4 px (fixed before this snapshot: floor --t-xs); the nav pushed pages sideways below ~384 px (fixed); light-theme margin marks 3.9:1 where they sit on a grid line (4.65:1 between lines); breadcrumbs and two summaries under 24 px (fixed). Focus visible on every figure control in both themes; no console errors; fonts 254–434 KB of 279–464 KB pages.

Priority issues
- P1 (fixed in R5) Charts on a phone: the svg kept 34rem and scrolled with no hint, so Fig. 9.1's bars looked equal. Now drawn as rows below a 40rem sheet.
- P1 (open, the author's call) The home page's first screen is written for the engineer: unglossed jargon in the results table and the figure's line; on a phone no board until y≈978. Changing what the home page leads with is the author's call (contract FIRST VIEWPORT).
- P2 (open) The step-through opens on its least interesting state: final position, then ten book plies with "no move yet". An affordance line and a start at the last book move would help.
- P2 (partly fixed) Reference marks on a phone: tap area now 28 × 26 px; still no return link from a note.
- P3 (partly fixed) Chapter 9 desktop opening congested by four glosses; the rail now lists every figure; the clip placeholder waits for R6.

Persona red flags: the fan on a phone meets ratings before a board, and "depth 142" unexplained; the engineer finds "1.04× fewer positions a second" ambiguous and two equal-time numbers (+541.1 row 85, +526.7 row 74) side by side without the reason (before/after the mate-stop fix).

Minor: the home score bar repeats 95.8%; the "all" count in "Or open it anywhere" reads as a typo; the chapter meta line orphans "4 FIGURES" on a phone; three figcaptions run ~85–91 characters a line.
