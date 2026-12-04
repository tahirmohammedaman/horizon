# Test suites (EPD)

Positions with known best moves, run with `horizon epd FILE --movetime MS`
(add `--net nets/gen2/final.hnn` for HorizonNN). A position is solved when
the engine plays a `bm` move, or plays none of its `am` moves. Results:
`docs/results/studies/tactics-suites.md`.

Fetched 2026-12-04 (G23) from public engine repositories; line endings
converted CRLF → LF, nothing else changed.

| file | positions | what | source | sha256 as downloaded (CRLF) | sha256 here (LF) |
|---|---|---|---|---|---|
| `wac.epd` | 300 | *Win at Chess* (Fred Reinfeld, 1958), the revised EPD ("wacnew"): 22 positions accept extra solutions found by later engine analysis, and WAC.274 gains `am Rd6` beside its `bm Rb6 Rg5+` (`horizon epd` scores by `bm` when a line has both) | [fsmosca/chess-artist `EPD/wacnew.epd`](https://github.com/fsmosca/chess-artist/blob/5367fe24ae79e9b1b8b4f936d6af74120d573246/EPD/wacnew.epd), commit `5367fe2` | `1ebfd06e1ae785a16323dff01ea4811c216b15f92d4cf6bc02a14d4e1e53d3eb` | `9bfb7b42cf5bbc7f3d60ff767ca3be460e0ae4d9110ef9a71ddf0bd7071d4d46` |
| `eret.epd` | 111 | *Eigenmann Rapid Engine Test* (Walter Eigenmann, 2017): harder, positional as well as tactical; 5 positions are `am` | [tryingsomestuff/Minic-Book_and_Test `TestSuite/eret.epd`](https://github.com/tryingsomestuff/Minic-Book_and_Test/blob/ee68106184e4db4198baf52b313ab3cec81ed13b/TestSuite/eret.epd), commit `ee68106` | `1a4f61cfc87be3f46e5ae81e89fbf5084c89f468c5398869348137547fe5be1e` | `63ba6febc4df93629b3d581ab6eb66c0df47bce161f6f0daa1313d1b5c761b22` |

Cross-checks made before using them:

- `wac.epd` against the original 300-position WAC EPD
  ([jwiegley/emacs-chess `wac.epd`](https://github.com/jwiegley/emacs-chess/blob/master/wac.epd),
  sha256 `51623a5c…5353`): same 300 FENs; the 22 differences are the
  revision's added solutions listed above.
- `eret.epd` against two other copies
  ([ChessCoach `ERET.epd`](https://github.com/chrisbutner/ChessCoach/blob/master/cpp/StrengthTests/ERET.epd),
  [igel `eret.epd`](https://github.com/vshcherbyna/igel/blob/master/tests/epds/eret.epd)):
  every FEN and every `bm`/`am` identical.
- Every solution in both files parses as a legal move in its position
  (`horizon epd` reports and skips any that does not; it skipped none).
