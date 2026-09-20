"""SPSA: tuning the search's scalar parameters by playing games.

The other half of D29. Texel fits the tables, because a least-squares fit
against a million positions is the right instrument for a shape; SPSA walks
the scalars in `params.h`, because they are few, they interact, and most of
them have no defensible loss function other than "does the engine win more".

**Simultaneous perturbation** is the whole trick. Measuring twenty-five
parameters one at a time means twenty-five experiments per step. SPSA moves
every parameter at once, by a random sign, plays one batch of games between
the two perturbed engines, and uses the single result as a noisy estimate of
the gradient along every axis at the same time. The noise is enormous and it
does not matter: each parameter's perturbation is independent of the others,
so over many iterations everything but its own contribution averages out.

Two things make it work here rather than merely run:

**The parameters come from the engine.** A tuning build lists every
registered parameter as a UCI spin option with its bounds (D9), so this asks
the binary what it has rather than being told, and a parameter added to
`params.h` is tunable the same day.

**Every iteration is a paired opening.** The two perturbed engines play the
same opening twice with colours reversed, so the opening's own bias cancels
inside the measurement instead of becoming gradient noise. That is the same
argument D26 makes about the SPRT, applied to a much noisier estimator that
needs it more.

What comes out is a *proposal*, never a patch. The tuned values go through
an SPRT against the untuned ones like anything else: SPSA optimises a noisy
objective over a fixed set of openings and can overfit them, and the only
thing that settles it is a fresh measurement (D8).
"""

from __future__ import annotations

import json
import math
import random
import time
from dataclasses import dataclass, field
from pathlib import Path

from .engine import Engine
from .match import MatchResult
from .pool import PoolConfig, run_pairs


@dataclass
class Parameter:
    """One tunable, as the engine describes itself."""

    name: str
    value: float
    lo: int
    hi: int

    # The perturbation this parameter should still be receiving at the end of
    # the run. Everything else about the schedule is derived from it, which
    # is the one number worth thinking about per parameter: how finely do we
    # care to resolve this?
    c_end: float = 0.0

    def __post_init__(self) -> None:
        if self.c_end <= 0.0:
            # A twentieth of the range, floored at one, because the engine
            # only reads integers and a perturbation that rounds away is not
            # a perturbation.
            self.c_end = max(1.0, (self.hi - self.lo) / 20.0)

    def clip(self, value: float) -> float:
        return min(max(value, float(self.lo)), float(self.hi))

    def as_option(self, value: float) -> str:
        return str(int(round(self.clip(value))))


def read_parameters(command: str | list[str], only: list[str] | None = None) -> list[Parameter]:
    """Ask the engine which parameters it has.

    Anything the engine offers as a spin option that is not one of the
    protocol's own is a tunable. Hard-coding the list here instead would mean
    a parameter added to `params.h` is silently not tuned -- which is the
    failure mode where nobody finds out for a milestone.
    """
    reserved = {"Hash", "Threads", "Ponder", "MultiPV", "Clear Hash", "EvalMode"}
    wanted = set(only or [])

    engine = Engine(command, name="spsa-probe")
    try:
        engine.send("uci")
        found: list[Parameter] = []

        while True:
            line = engine.expect("")
            if line.startswith("uciok"):
                break
            if not line.startswith("option name "):
                continue

            fields = line.split()
            if "type" not in fields or fields[fields.index("type") + 1] != "spin":
                continue

            name = " ".join(fields[2 : fields.index("type")])
            if name in reserved:
                continue
            if wanted and name not in wanted:
                continue

            def field(key: str) -> int:
                return int(fields[fields.index(key) + 1])

            found.append(
                Parameter(name=name, value=float(field("default")), lo=field("min"), hi=field("max"))
            )
    finally:
        engine.quit()

    if wanted:
        missing = wanted - {p.name for p in found}
        if missing:
            raise SystemExit(
                f"the engine has no tunable called {', '.join(sorted(missing))}.\n"
                "Is this a build configured with -DHORIZON_TUNE=ON?"
            )

    return found


@dataclass
class Schedule:
    """The gain sequences.

    The shapes are Spall's, and the constants are the ones the chess-engine
    world has converged on: the perturbation decays slowly so that late
    iterations still explore, and the step decays faster so that they settle.

    `r_end` is the only free knob, and it sets how far a parameter can travel
    per unit of measured advantage. Too large and the walk is a random one;
    too small and a thousand games move nothing.
    """

    iterations: int
    alpha: float = 0.602
    gamma: float = 0.101
    r_end: float = 0.0020

    @property
    def stability(self) -> float:
        # Spall's rule of thumb: a tenth of the run, so the first steps are
        # damped rather than wild while the gradient estimate is worthless.
        return 0.1 * self.iterations

    def c(self, param: Parameter, k: int) -> float:
        c0 = param.c_end * self.iterations**self.gamma
        return c0 / (k + 1) ** self.gamma

    def a(self, param: Parameter, k: int) -> float:
        a_end = self.r_end * param.c_end**2
        a0 = a_end * (self.stability + self.iterations) ** self.alpha
        return a0 / (self.stability + k + 1) ** self.alpha


@dataclass
class Iteration:
    k: int
    score: float  # for the plus side, 0..1
    pairs: int
    seconds: float
    values: dict[str, float]


@dataclass
class Tuner:
    engine: str
    parameters: list[Parameter]
    schedule: Schedule
    openings: list[list[str]]
    go: str
    concurrency: int = 4
    pairs_per_iteration: int = 8
    seed: int = 0
    referee: str | None = None

    history: list[Iteration] = field(default_factory=list)
    started: float = field(default_factory=time.time)

    def __post_init__(self) -> None:
        self._rng = random.Random(self.seed)

    # -- one step ----------------------------------------------------------
    def perturb(self, k: int) -> tuple[dict[str, str], dict[str, str], dict[str, int]]:
        """The two option sets for iteration `k`, and the signs used."""
        plus: dict[str, str] = {}
        minus: dict[str, str] = {}
        signs: dict[str, int] = {}

        for param in self.parameters:
            sign = self._rng.choice((-1, 1))
            step = self.schedule.c(param, k)

            signs[param.name] = sign
            plus[param.name] = param.as_option(param.value + sign * step)
            minus[param.name] = param.as_option(param.value - sign * step)

        return plus, minus, signs

    def step(self, k: int) -> Iteration:
        plus, minus, signs = self.perturb(k)

        # A different slice of the book every iteration. Reusing one opening
        # would tune the engine to it, and the whole estimate is already
        # noisy enough without adding a fixed bias to it.
        start = (k * self.pairs_per_iteration) % len(self.openings)
        openings = [
            self.openings[(start + i) % len(self.openings)]
            for i in range(self.pairs_per_iteration)
        ]

        began = time.time()
        result: MatchResult = run_pairs(
            PoolConfig(
                engine_a=self.engine,
                engine_b=self.engine,
                go=self.go,
                referee_path=self.referee,
                options_a=plus,
                options_b=minus,
            ),
            openings,
            concurrency=min(self.concurrency, self.pairs_per_iteration),
        )

        if not result.clean:
            raise RuntimeError(
                "an engine played an illegal move or crashed during tuning; "
                "the parameters are not the problem, the engine is"
            )

        wins, losses, draws = result.penta.trinomial()
        games = wins + losses + draws
        score = (wins + draws / 2.0) / games if games else 0.5

        # The gradient of the loss along each axis, estimated from one number.
        #
        # Loss is -score, so a plus side that scored above half means moving
        # in +sign was good, and the parameter travels that way. The
        # perturbation divides out, which is why a small one late in the run
        # takes larger steps for the same measured advantage -- that is the
        # method working, not a bug.
        advantage = score - 0.5

        for param in self.parameters:
            c = self.schedule.c(param, k)
            a = self.schedule.a(param, k)
            param.value = param.clip(param.value + a * advantage * signs[param.name] / c)

        iteration = Iteration(
            k=k,
            score=score,
            pairs=result.pairs,
            seconds=time.time() - began,
            values={p.name: p.value for p in self.parameters},
        )
        self.history.append(iteration)
        return iteration

    # -- results -----------------------------------------------------------
    def tuned(self) -> dict[str, int]:
        return {p.name: int(round(p.value)) for p in self.parameters}

    def moved(self, defaults: dict[str, int]) -> list[tuple[str, int, int]]:
        """(name, from, to) for the parameters that actually moved."""
        out = []
        for name, value in self.tuned().items():
            if value != defaults[name]:
                out.append((name, defaults[name], value))
        return sorted(out, key=lambda row: -abs(row[2] - row[1]))

    def save(self, path: str | Path, defaults: dict[str, int]) -> None:
        Path(path).write_text(
            json.dumps(
                {
                    "engine": self.engine,
                    "go": self.go,
                    "iterations": len(self.history),
                    "pairsPerIteration": self.pairs_per_iteration,
                    "seed": self.seed,
                    "elapsed": time.time() - self.started,
                    "defaults": defaults,
                    "tuned": self.tuned(),
                    "moved": [
                        {"name": n, "from": f, "to": t} for n, f, t in self.moved(defaults)
                    ],
                    "bounds": {p.name: [p.lo, p.hi] for p in self.parameters},
                    "history": [
                        {"k": i.k, "score": round(i.score, 4), "values": {
                            n: round(v, 3) for n, v in i.values.items()}}
                        for i in self.history
                    ],
                },
                indent=2,
            )
            + "\n"
        )

    def setoption_lines(self) -> str:
        """The tuned values as a block of `--option-a` flags, ready to paste
        into an SPRT command. The next step is always a measurement."""
        return " ".join(f"--option-a {name}={value}" for name, value in self.tuned().items())


def smoothed(history: list[Iteration], window: int = 20) -> float:
    """The mean score of the last `window` iterations.

    Not a measure of progress -- both sides are perturbed, so it sits at 0.5
    however well the tuning is going. It is a check that the *harness* is
    working: a run that drifts well away from 0.5 means the two sides are not
    symmetric, which is a bug in the pairing rather than a discovery.
    """
    if not history:
        return 0.5
    recent = history[-window:]
    return sum(i.score for i in recent) / len(recent)


def elo_of(advantage: float) -> float:
    advantage = min(max(advantage, 1e-6), 1 - 1e-6)
    return -400.0 * math.log10(1.0 / advantage - 1.0)
