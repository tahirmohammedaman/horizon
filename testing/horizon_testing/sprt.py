"""Pentanomial scoring and the sequential probability ratio test.

Two ideas, and both of them are about getting more information out of the
same number of games.

**Pentanomial scoring.** Openings are played twice with colours reversed, so
the natural unit of observation is the *pair*, not the game. A pair scores
0, 1/2, 1, 3/2 or 2 points, which after normalising to [0, 1] gives the five
categories this module counts. Treating the two halves of a pair as
independent games throws away the fact that they shared an opening -- and
that correlation is exactly what makes paired openings worth running. The
variance of the pair score is materially smaller than twice the variance of a
game score, so the same games buy a narrower interval.

**SPRT.** A fixed-length match asks "how strong is this patch?" when the
question actually being asked is "is this patch worth keeping?". The
sequential test answers the second one and stops as soon as it can, which for
a clearly good or clearly bad patch is far sooner than any fixed budget.

The likelihood ratio here is the *generalised* one: the null and alternative
are each a point hypothesis about the mean pair score, but the shape of the
distribution over the five categories is a nuisance parameter. It is handled
by maximum likelihood under each hypothesis -- fit the observed counts as
closely as possible subject to having the hypothesised mean -- which is the
empirical-likelihood construction and what Fishtest does. The alternative,
assuming a normal approximation with the sample variance, is close for large
samples and noticeably wrong early, which is when a sequential test is most
likely to be near a boundary.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

# A pair scores 0, 1/2, 1, 3/2 or 2 points; normalised to [0, 1] so that the
# mean of the pair score equals the per-game score and the conversion to Elo
# is the ordinary one.
PAIR_VALUES = (0.0, 0.25, 0.5, 0.75, 1.0)

PAIR_NAMES = ("LL", "LD", "LW/DD", "WD", "WW")

# Keeps the hypothesised mean strictly inside the convex hull of the observed
# support, which is what the constrained fit below needs in order to exist.
# Small enough to be invisible once a few dozen pairs are in; large enough
# that a run of identical results does not divide by zero.
REGULARISATION = 1e-3


def expected_score(elo: float) -> float:
    """The logistic model: expected points per game at a given Elo difference."""
    return 1.0 / (1.0 + math.pow(10.0, -elo / 400.0))


def elo_from_score(score: float) -> float:
    score = min(max(score, 1e-9), 1.0 - 1e-9)
    return -400.0 * math.log10(1.0 / score - 1.0)


def _fit_with_mean(weights: list[float], mu: float) -> list[float]:
    """The distribution closest to `weights` that has mean `mu`.

    Closest in the likelihood sense: it maximises sum(n_i log p_i) subject to
    the probabilities summing to one and their mean being mu. Introducing a
    multiplier for the mean constraint gives

        p_i = w_i / (1 + theta (x_i - mu))

    and the sum-to-one constraint then follows for free once theta solves

        sum_i w_i (x_i - mu) / (1 + theta (x_i - mu)) = 0.

    That function is strictly decreasing in theta on the interval where every
    denominator stays positive, so bisection on that interval always finds
    the root and never leaves the feasible region -- which Newton's method,
    started badly, will happily do.
    """
    # The sum-to-one constraint below comes out for free *only* if the input
    # weights already sum to one, so normalise rather than trust the caller.
    total = sum(weights)
    weights = [w / total for w in weights]

    deltas = [x - mu for x in PAIR_VALUES]

    # Feasible theta keeps 1 + theta*d_i > 0 for every category with weight.
    low, high = -math.inf, math.inf
    for w, d in zip(weights, deltas):
        if w <= 0.0 or d == 0.0:
            continue
        bound = -1.0 / d
        if d > 0.0:
            low = max(low, bound)
        else:
            high = min(high, bound)

    if not math.isfinite(low):
        low = -1e9
    if not math.isfinite(high):
        high = 1e9

    def g(theta: float) -> float:
        return sum(w * d / (1.0 + theta * d) for w, d in zip(weights, deltas) if w > 0.0)

    # Shrink off the open ends so the first evaluations are finite.
    lo = low + 1e-12 * max(1.0, abs(low))
    hi = high - 1e-12 * max(1.0, abs(high))

    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if g(mid) > 0.0:
            lo = mid
        else:
            hi = mid

    theta = 0.5 * (lo + hi)
    return [w / (1.0 + theta * d) for w, d in zip(weights, deltas)]


@dataclass(frozen=True)
class EloInterval:
    """Elo with a 95% interval. Never constructed without the interval."""

    estimate: float
    margin: float
    score: float
    pairs: int

    @property
    def games(self) -> int:
        return 2 * self.pairs

    @property
    def lower(self) -> float:
        return self.estimate - self.margin

    @property
    def upper(self) -> float:
        return self.estimate + self.margin

    @property
    def significant(self) -> bool:
        return self.lower > 0.0 or self.upper < 0.0

    def __str__(self) -> str:
        return f"{self.estimate:+.1f} +/- {self.margin:.1f} Elo ({self.games} games)"


@dataclass
class Pentanomial:
    """Counts of paired-game outcomes, from A's point of view.

    Index 0 is A losing both halves of the pair, index 4 is winning both.
    """

    counts: list[int]

    def __init__(self, counts: list[int] | None = None) -> None:
        self.counts = list(counts) if counts else [0, 0, 0, 0, 0]
        if len(self.counts) != 5:
            raise ValueError("a pentanomial has exactly five categories")

    # -- accumulation ------------------------------------------------------
    def add(self, points: float) -> None:
        """Record one pair by the points A scored in it: 0, 0.5, 1, 1.5 or 2."""
        index = int(round(points * 2.0))
        if not 0 <= index <= 4 or abs(points * 2.0 - index) > 1e-9:
            raise ValueError(f"a pair scores 0, 0.5, 1, 1.5 or 2 points, not {points}")
        self.counts[index] += 1

    def merge(self, other: "Pentanomial") -> None:
        self.counts = [a + b for a, b in zip(self.counts, other.counts)]

    # -- summary statistics ------------------------------------------------
    @property
    def pairs(self) -> int:
        return sum(self.counts)

    @property
    def games(self) -> int:
        return 2 * self.pairs

    @property
    def score(self) -> float:
        """Points per game, which is also the mean normalised pair score."""
        if not self.pairs:
            return 0.5
        return sum(n * x for n, x in zip(self.counts, PAIR_VALUES)) / self.pairs

    @property
    def variance(self) -> float:
        """Variance of the normalised pair score."""
        if self.pairs < 2:
            return 0.0
        mean = self.score
        return sum(n * (x - mean) ** 2 for n, x in zip(self.counts, PAIR_VALUES)) / self.pairs

    def trinomial(self) -> tuple[int, int, int]:
        """(wins, losses, draws) in games, recovered from the pair counts.

        Lossy on purpose: the middle category merges a win-and-loss pair with
        a double draw, and those are two different things. Provided only for
        printing a familiar +w =d -l line next to the real statistics.
        """
        n = self.counts
        wins = 2 * n[4] + n[3] + n[2] // 2
        losses = 2 * n[0] + n[1] + n[2] // 2
        draws = self.games - wins - losses
        return wins, losses, draws

    def elo(self) -> EloInterval | None:
        """Elo and a 95% interval from the pair-score distribution."""
        if self.pairs < 2:
            return None

        mean = self.score
        stderr = math.sqrt(self.variance / self.pairs)
        if stderr == 0.0:
            # Every pair scored identically. The interval is not zero-width,
            # it is unbounded -- say so by refusing to report one.
            return None

        low = min(max(mean - 1.96 * stderr, 1e-9), 1.0 - 1e-9)
        high = min(max(mean + 1.96 * stderr, 1e-9), 1.0 - 1e-9)

        return EloInterval(
            estimate=elo_from_score(mean),
            margin=(elo_from_score(high) - elo_from_score(low)) / 2.0,
            score=mean,
            pairs=self.pairs,
        )

    def __str__(self) -> str:
        return "  ".join(f"{name} {n}" for name, n in zip(PAIR_NAMES, self.counts))


@dataclass(frozen=True)
class SprtStatus:
    llr: float
    lower: float
    upper: float
    verdict: str  # "continue" | "accepted" | "rejected"

    @property
    def decided(self) -> bool:
        return self.verdict != "continue"

    @property
    def progress(self) -> float:
        """How far the test has travelled towards whichever bound it is nearest."""
        bound = self.upper if self.llr >= 0.0 else self.lower
        return min(1.0, abs(self.llr / bound)) if bound else 0.0


@dataclass(frozen=True)
class Sprt:
    """A sequential test of elo0 against elo1 at error rates alpha and beta.

    The conventional bounds: [0, 5] for a patch that claims to gain, so the
    null is "no gain at all"; [-3, 1] for a simplification, where the null is
    "this loses 3 Elo" and passing means it is near enough to neutral to be
    worth taking for the simpler code.
    """

    elo0: float = 0.0
    elo1: float = 5.0
    alpha: float = 0.05
    beta: float = 0.05

    @property
    def lower_bound(self) -> float:
        return math.log(self.beta / (1.0 - self.alpha))

    @property
    def upper_bound(self) -> float:
        return math.log((1.0 - self.beta) / self.alpha)

    def llr(self, penta: Pentanomial) -> float:
        """The generalised log-likelihood ratio of elo1 against elo0."""
        if penta.pairs == 0:
            return 0.0

        # Regularise before fitting: a hypothesised mean outside the observed
        # support has no distribution to fit, and early on the support is
        # often a single category.
        counts = [n + REGULARISATION for n in penta.counts]
        total = sum(counts)
        weights = [n / total for n in counts]

        mu0 = expected_score(self.elo0)
        mu1 = expected_score(self.elo1)

        p0 = _fit_with_mean(weights, mu0)
        p1 = _fit_with_mean(weights, mu1)

        return sum(
            n * (math.log(a) - math.log(b))
            for n, a, b in zip(counts, p1, p0)
            if n > 0.0 and a > 0.0 and b > 0.0
        )

    def status(self, penta: Pentanomial) -> SprtStatus:
        value = self.llr(penta)

        if value >= self.upper_bound:
            verdict = "accepted"
        elif value <= self.lower_bound:
            verdict = "rejected"
        else:
            verdict = "continue"

        return SprtStatus(
            llr=value,
            lower=self.lower_bound,
            upper=self.upper_bound,
            verdict=verdict,
        )

    def __str__(self) -> str:
        return (
            f"SPRT[{self.elo0:g}, {self.elo1:g}] "
            f"alpha={self.alpha:g} beta={self.beta:g} "
            f"bounds [{self.lower_bound:.2f}, {self.upper_bound:.2f}]"
        )
