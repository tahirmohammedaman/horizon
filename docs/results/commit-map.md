# Commit map — old hashes to the published history

On 2026-10-22 the history was rewritten to remove AI attribution lines from
commit messages (D41). No tree changed, only messages, so every commit after
the first rewritten one got a new hash. Measurements were recorded under the
**old** hashes, and those are what the binaries in `data/bin/` are named after
and what the verbatim logs in `raw/` print.

The prose in this directory has been updated to the new hashes. This table
is how to read anything that still carries an old one, `raw/` above all. It
is generated from git: subjects are unique, so each old commit maps to
exactly one new one.

| new (`main`) | before session-link strip | before co-author strip | subject |
|---|---|---|---|
| `27e84b2` | — | — | chore: initialize repository |
| `fee9353` | — | — | build: add cmake build system, toolchain setup and CI |
| `66a6042` | — | — | feat(core): add bitboards, magic attack generation and zobrist keys |
| `f11ea07` | `16b169a` | `8958cb9` | feat(core): add position, make/unmake, movegen, FEN/SAN and perft |
| `93fa300` | `226a0b3` | `001fc41` | feat(uci): add UCI loop, material eval, search, bench and perft tools |
| `05c7f46` | `837f738` | `eedc1db` | fix(position): detect castling that gives check through the vacated king square |
| `3ec3f6a` | `57b5d96` | `ea57df9` | feat(search): add transposition table, PVS, aspiration windows and staged ordering |
| `ef276e2` | `cca91da` | `15ae555` | feat(testing): add the paired-opening match runner |
| `21e75f3` | `d8aae22` | `f242147` | fix(uci): report a draw by repetition only on the third occurrence |
| `6a2cbe8` | `a93997a` | `be56316` | fix(uci): serialise engine output; two threads were writing to one stream |
| `c043191` | `77fe767` | `2425c41` | feat(search): add Tier 2 pruning, reductions and continuation history |
| `717c6ee` | `205dd5d` | `b80f731` | build: fail on an unknown build type, and name variant build dirs separately |
| `631d744` | `46cd2ee` | `64c4b47` | feat(testing): add pentanomial SPRT, a parallel runner and a test queue |
| `4e2d27f` | `492c303` | `1d163a0` | fix(search): honour an explicit depth or node limit after finding a mate |
| `3d6d7ad` | `879ddce` | `3b4b767` | feat(eval): add tapered evaluation and piece-square tables |
| `818962d` | `61b277d` | `05a21b6` | feat(eval): add mobility, bishop pair, rook files and outposts |
| `a081570` | `819e4e7` | `7cccd19` | feat(eval): add pawn structure and a pawn hash table |
| `99df9bf` | `cc3575d` | `5a7cc5d` | feat(eval): add king safety, shelter and pawn storm |
| `b3dd650` | `57eac3a` | `e354139` | feat(uci): add a `moves` command listing legal moves with SAN |
| `70b5363` | `79190d1` | `2756959` | feat(server): FastAPI backend with an engine pool and live game sessions |
| `8e44046` | `e82a019` | `0e01dc3` | feat(web): Play and Watch pages on a hand-rolled SVG board |
| `5e659be` | `9f12da0` | `33aa4b5` | feat(eval): make the evaluation tables tunable, and add Texel and SPSA |
| `beed758` | `e535191` | `faf9e32` | fix(texel): fit only where there is evidence, and stop on held-out error |
| `c13c433` | `6411dea` | `d5c5657` | docs: record M8, deduplicate the progress log |
| `907b57e` | `5512c0b` | `9f8210c` | ci: build the backend, the frontend and both tuning variants; fix the bench check |
| `fa278b7` | `cda83ef` | `6f8e1d4` | docs: bring the README's status and build instructions up to date |
| `1200bdd` | `4b20d2b` | `83cf631` | feat(texel): hold table means, add an L2 prior, and let fits be applied partway |
| `f6567ba` | `1d31316` | `cffcc8d` | feat(data): a 32-byte packed training record, and pack/unpack tools |
| `23c5fac` | `8d908d1` | `e999296` | feat(nnue): int16 inference, incremental accumulator and runtime SIMD dispatch |
| `f75d28c` | `778c73f` | `5a5f139` | feat(train): PyTorch trainer, Lichess extractor, exporter and parity dump |
| `ce48607` | `60bcb10` | `9857234` | feat(search): quiet checks at the first quiescence ply |
| `e345f56` | `9e32c67` | `bb6ba15` | feat(eval): apply Texel fit (gen3, shrink 0.5) to classic eval tables |
| `960761c` | `1c55172` | `b2e160c` | feat(eval): threats -- pieces attacked by cheaper pieces, and hanging pieces |
| `bbee19f` | `ebad59b` | `6470bf3` | test(eval): measured storm shape, and a king test that is a middlegame |
| `4e02c9e` | `e607106` | `0f2bc1d` | feat(eval): passed pawns -- king proximity and a free stop square |
| `0bead8b` | `242b9b3` | `f606f72` | docs: a tracked results record -- every measurement, study and cost so far |
| `7d94492` | — | — | chore: enforce LF line endings via .gitattributes |

`—` means the commit was not rewritten by that pass (same hash).
