"""Elo from a match score, always as an interval.

The rule this module exists to enforce: never report a bare point estimate.
"+8 Elo" and "+8 Elo +/- 14" look almost identical on a page and mean
completely different things -- the first claims an improvement, the second
says the test could not tell. Roughly a third of plausible-looking chess
patches are neutral or negative, so the interval is the entire signal.
"""

from __future__ import annotations

import math
from dataclasses import dataclass


@dataclass(frozen=True)
class Elo:
    estimate: float
    margin: float  # half-width of the 95% interval
    score: float  # fraction of a point per game
    games: int

    @property
    def lower(self) -> float:
        return self.estimate - self.margin

    @property
    def upper(self) -> float:
        return self.estimate + self.margin

    @property
    def significant(self) -> bool:
        """True when the interval excludes zero."""
        return self.lower > 0 or self.upper < 0

    def __str__(self) -> str:
        return f"{self.estimate:+.0f} +/- {self.margin:.0f} Elo ({self.games} games)"


def _elo_from_score(score: float) -> float:
    # The standard logistic conversion. Clamped, because a 100% score is
    # infinitely strong on paper and merely "we did not play enough games" in
    # practice.
    score = min(max(score, 1e-6), 1 - 1e-6)
    return -400.0 * math.log10(1.0 / score - 1.0)


def elo_with_interval(wins: int, losses: int, draws: int) -> Elo | None:
    """Elo difference and a 95% interval, from trinomial counts.

    Pentanomial scoring over paired game *pairs* has materially lower variance
    and is what the SPRT harness will use in M6. This is the trinomial version:
    correct, just wider than it needs to be.
    """
    games = wins + losses + draws
    if games == 0:
        return None

    score = (wins + 0.5 * draws) / games

    # Variance of the per-game score, then propagated through the logistic by
    # converting the score interval rather than differentiating it -- which
    # stays honest near 0% and 100%, where the derivative blows up.
    variance = (
        wins * (1.0 - score) ** 2 + losses * score**2 + draws * (0.5 - score) ** 2
    ) / (games * games)
    stderr = math.sqrt(variance)

    low = min(max(score - 1.96 * stderr, 1e-6), 1 - 1e-6)
    high = min(max(score + 1.96 * stderr, 1e-6), 1 - 1e-6)

    estimate = _elo_from_score(score)
    margin = (_elo_from_score(high) - _elo_from_score(low)) / 2.0

    return Elo(estimate=estimate, margin=margin, score=score, games=games)
