---
target: the showcase site home and chapter
total_score: 19
max_score: 36
na_heuristics: 5
p0_count: 0
p1_count: 3
target_identity: "file:C:\\Users\\tahir\\projects\\horizon\\site\\src\\pages\\index.astro"
target_fingerprint: "sha256:2e982d59835ebaee65a0312642a7f4b4df405be3de68e298273463870df4d3ba"
target_path: "C:\\Users\\tahir\\projects\\horizon\\site\\src\\pages\\index.astro"
timestamp: 2026-11-03T07-58-46Z
slug: src-pages-index-astro
closed: true
---
Method: dual-agent (A: design review · B: detector + Playwright evidence)

Design health 19/36 (53%, Acceptable; heuristic 5 n/a, no inputs).
1 Status 2 · 2 Real world 2 · 3 Control 3 · 4 Consistency 3 · 5 n/a · 6 Recognition 2 · 7 Flexibility 2 · 8 Minimalism 2 · 9 Error recovery 1 · 10 Help 2

Specificity: half-authored. The content system (hook / under the hood / evidence, engine colours, sourced charts) is this project's own; the shell (dark terminal palette, mono headings, 4-up stat strip, 3-col equal cards) is the stock dev-tool landing page. No chessboard on the home page; its largest element is an empty clip placeholder.

Priority issues
- P1 Home hero and every clip are empty 16:9 placeholders until G22: the first impression reads as broken.
- P1 Evidence links land on page tops ("row 85" -> top of the ledger; rows have no ids).
- P1 Jargon in the fan layer (CCRL, ± ~100 calibration, cmp-50ms, g14-movetime-live, gen0) with no in-context definitions.
- P2 IA: Stories missing from nav; Decisions/Method/Clips at nav level; phone nav scrolls sideways; no chapter TOC.
- P2 Accessibility: --fg-faint fails AA in both themes (3.6-3.9); light-theme --nn 4.23 and --classic 4.46 on the ground; no :focus-visible style; boards announced as "chess board" only; chapter pages skip h2 (Story/Game render h3 under h1); /games/ overflows at 390px (Board inline width 360, override only shipped with Position.astro); nav and replay tap targets 22px.

Detector: side-tab on .stat (engine colour, arguably intended); low-contrast x3 tokens; skipped-heading; kicker-above-heading x2; line-length ~150ch on the chapter at 1440.
Weight: 97-116 KB per page, two latin woff2 files. Good.
