# Horizon

Two chess engines sharing one search, built from scratch in C++20 with no chess
libraries. They differ only in how they judge a position:

- **HorizonClassic** adds up handcrafted, tuned terms.
- **HorizonNN** asks a neural network (NNUE) trained on Lichess evaluations and two
  generations of its own self-play.

Same search, same move generator, same time management. That makes the match between
them a controlled experiment on one question: **how much is a neural network evaluation
worth, measured honestly?**

> **Status: in progress.** Both engines are built, trained and measured. The public
> write-up (`site/`) works locally; playing in the browser and downloadable builds are
> still to come. A robot arm that plays Horizon's moves on a real board is being designed in
> [horizon-arm](https://github.com/tahirmohammedaman/horizon-arm).

## The answer so far

| HorizonNN (gen2) against HorizonClassic | Elo | games |
|---|---|---|
| **Equal time, 50 ms a move (headline)** | **+541 ± 48** | 1000 |
| Equal time, 10 s + 0.1 s clock | +552 ± 46 | 1000 |
| Equal nodes, 20k a move | +545 ± 50 | 1000 |
| Equal depth, 8 plies (diagnostic only) | +489 ± 40 | 1000 |

- **Speed:** the network costs 1.04× in nodes per second and needs 44% fewer nodes to
  reach depth 13.
- **Public scale:** about 3198 (NN) and 2800 (Classic) CCRL Blitz, anchored to
  Stockfish 19's limited-strength levels, with ±28 / ±41 statistical error and roughly
  ±100 of calibration error on both.
- **Generations:** gen0 +348 ± 30 over Classic, gen1 +106 ± 25 over gen0, gen2 +24 ± 12
  over gen1 (20k nodes). The last step was not significant at equal time.

Every number comes with its conditions, raw output and wall time in
[`docs/results/`](docs/results/README.md). Start with the
[comparison](docs/results/studies/comparison.md), the
[rating anchor](docs/results/studies/rating-anchor.md) and the
[bugs found by playing](docs/results/studies/bugs-found-by-playing.md). The story version,
with games and recordings, is in [`docs/showcase/`](docs/showcase/README.md).

## What it took

| | |
|---|---|
| Training | 24 h 22 min on the GPU: gen0 8 h 06 min, gen1 8 h 23 min, gen2 7 h 53 min, 200 epochs and 20.0B samples each |
| Self-play | 34 h 23 min on 14 threads: gen0 and gen1 played themselves 3.49M times, for 400M positions |
| Machine | one ASUS ROG Zephyrus G14: Ryzen 9 7940HS (8C/16T, AVX-512), RTX 4060 Laptop 8 GB, 15 GB RAM |

HorizonClassic was built and tuned before that on a Lenovo Yoga (i7-1360P). Every run is in
[`docs/results/timeline.md`](docs/results/timeline.md).

## How it works

| Part | What it is |
|---|---|
| Engine | C++20, bitboards with magic / PEXT dispatch, speaks UCI |
| Search | PVS, transposition table, quiescence, modern pruning and reductions (single-threaded) |
| HorizonClassic | tapered handcrafted evaluation, Texel and SPSA tuned |
| HorizonNN | perspective NNUE, 768 → 512×2 → 1, SCReLU, int16; scalar, AVX2 and AVX-512 chosen at runtime |
| Training | PyTorch, 242.0M Lichess positions plus 192.5M of self-play for gen2 |
| Testing | self-hosted match and SPRT harness, pentanomial statistics, referee on every move |
| Site | Astro, built from the record in `docs/` |
| API | FastAPI, drives engine processes over UCI (SQLite by default) |

**One rules implementation.** Only the engine knows the rules of chess. The API, the test
harness and the training pipeline all ask it for legal moves, game status and filtering.

**Exact inference.** The engine must match an independent integer reference exactly on every
SIMD path, and the parity tests were verified by breaking the engine on purpose.

**Three ways to compare.** Equal time is the headline because it charges the network for its
cost per node. Equal nodes is reproducible and used for regression tests. Equal depth is a
diagnostic and never the headline.

## Build

A C++20 compiler, CMake ≥ 3.20 and Ninja:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
./build/horizon bench
```

Any UCI chess GUI can drive `horizon`. From a shell it also answers `perft`, `bench`, `eval`,
`status` and `moves`. Trained nets aren't in git, so a fresh clone builds HorizonClassic.

<details>
<summary>The site and the API</summary>

The write-up (Node 22, see [`site/README.md`](site/README.md)):

```bash
cd site && pnpm install
pnpm start          # build, check every link, open http://localhost:4321
```

The API, a local tool that implements no chess rules itself:

```bash
python3 -m venv .venv && .venv/bin/pip install -e "server[dev]"
scripts/serve.sh    # :8000
```

</details>

## Layout

```
engine/    the engine: board, search, both evaluations, datagen and tuning tools
train/     PyTorch trainer, data extraction, net export
testing/   match runner, SPRT, SPSA, opening books, viewers
tests/     unit, perft and parity tests
server/    FastAPI backend
site/      the write-up
docs/      results (the measured record) and showcase (stories, games, recordings)
```

## Roadmap

- [x] Move generation, search, perft verification
- [x] SPRT testing harness
- [x] HorizonClassic, tuned (+112.6 ± 8.1 Elo from tuning and new terms, [study](docs/results/studies/m9-tuning.md))
- [x] NNUE training pipeline and self-play data generation
- [x] HorizonNN: three generations, measured against Classic and Stockfish
- [x] Showcase site, built locally
- [ ] Multithreaded search (Lazy SMP)
- [ ] Play in the browser (WebAssembly)
- [ ] Downloadable UCI builds of both engines
- [ ] Publish the site

## License

[MIT](LICENSE)
