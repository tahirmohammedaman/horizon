# Horizon

Two chess engines sharing one search core, built from scratch — no chess
libraries for board representation, move generation, or rules logic.

- **HorizonClassic** — handcrafted, tuned evaluation.
- **HorizonNN** — NNUE network trained on distilled Stockfish evaluations and
  successive generations of self-play.

Same search, same move generator, same time management. The only difference is
the evaluation function, which makes the comparison between them a controlled
experiment rather than a vibe.

> **Status:** early development. See the roadmap section below.

---

## Why this exists

Most "I built a chess engine" projects stop at alpha-beta with piece-square
tables. This one is trying to answer a narrower and more interesting question:

**How much is a neural network evaluation actually worth, measured honestly?**

Answering that properly requires the engine to be strong enough that the
difference isn't noise, the search to be identical on both sides, and the
benchmarking methodology to not quietly favour one of them. Most of the
engineering here is in service of that.

---

## Architecture

| Component | Stack |
|---|---|
| Engine core | C++20, bitboards with magic/PEXT runtime dispatch |
| Search | PVS, transposition table, quiescence, modern pruning, Lazy SMP |
| HorizonClassic | Tapered handcrafted eval, Texel + SPSA tuned |
| HorizonNN | Perspective NNUE, king-bucketed inputs, int16 quantized, AVX-512/AVX2 dispatch |
| Training | PyTorch, custom sparse trainer |
| Backend | Python, FastAPI, Postgres |
| Frontend | TypeScript, React, hand-rolled SVG board |
| Testing | Self-hosted SPRT harness with pentanomial statistics |

The engine speaks **UCI**, so it works with any standard chess GUI and any
standard testing tool — and any other UCI engine can be plugged into the arena
as a config entry.

### One rules implementation

The engine is the only component that knows the rules of chess. The backend,
the frontend, and the test harness all ask it for legal moves and game status.
Two independent rules implementations inevitably drift apart, and the resulting
bugs are miserable to chase.

---

## Benchmarking methodology

Comparing two engines whose evaluations run at different speeds is the
interesting methodological problem here, so results are reported three ways:

- **Equal wall-clock** — the headline. The only metric that answers "which
  engine is stronger," and it correctly charges the network for its cost per
  node.
- **Equal nodes** — reproducible, used for regression testing.
- **Equal depth** — an eval-quality diagnostic only. It systematically flatters
  the network, so it is never reported as the headline result.

Elo figures are always published with 95% confidence intervals and the NPS
ratio between the engines.

Every measurement made so far — each SPRT and match, every tuning run and
dataset, and what each cost in wall-clock time — is recorded as it happens
in [`docs/results/`](docs/results/README.md).

---

## Roadmap

- [x] Architecture and specification
- [x] Bitboards, move generation, perft verification
- [x] Search core
- [x] SPRT testing harness
- [x] HorizonClassic evaluation
- [x] Evaluation tuning — Texel for the tables, SPSA for the scalars (+112.6 ± 8.1 Elo, [study](docs/results/studies/m9-tuning.md))
- [x] Backend and web frontend
- [ ] NNUE training pipeline and self-play data generation
- [ ] HorizonNN
- [ ] Results writeup

---

## Building

### The engine

Requires a C++20 compiler, CMake ≥ 3.20, and Ninja.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
./build/horizon bench
```

`horizon` speaks UCI, so any chess GUI can drive it. It also answers
`perft`, `bench`, `eval`, `status` and `moves` directly from a shell.

### The showcase site

`site/` is the project's public write-up: the story of both engines, the
games, the clips and every measurement behind them, built from the
project's own record (see [`site/README.md`](site/README.md)). Node 22:

```bash
cd site && pnpm install
pnpm start          # build, check every link, open http://localhost:4321
```

### The API

`server/` is a FastAPI backend that drives engine processes over UCI and
implements no chess rules itself. It is a local tool; the browser front end
it once served was retired in favour of the site (D56).

```bash
python3 -m venv .venv && .venv/bin/pip install -e "server[dev]"
scripts/serve.sh                                                       # :8000
```

---

## License

[MIT](LICENSE).
