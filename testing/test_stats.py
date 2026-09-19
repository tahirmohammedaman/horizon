#!/usr/bin/env python3
"""Tests for the pentanomial statistics and the sequential test.

    testing/test_stats.py            # fast checks
    testing/test_stats.py --slow     # plus the Monte-Carlo error-rate checks

The interesting tests here are the simulated ones. An SPRT implementation
that is subtly wrong still produces plausible-looking LLR numbers that move
in the right direction; the only way to find out whether it actually holds
its advertised error rates is to run it many times against a known truth and
count how often it gets the answer wrong. That is the same argument the
engine's match harness makes about correctness, applied to the harness
itself.
"""

from __future__ import annotations

import math
import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing.sprt import (  # noqa: E402
    PAIR_VALUES,
    Pentanomial,
    Sprt,
    _fit_with_mean,
    elo_from_score,
    expected_score,
)

SLOW = "--slow" in sys.argv


def simulate_pair(rng: random.Random, elo: float, draw_rate: float) -> float:
    """Points A scores in one pair of games, under a simple Elo-plus-draws model.

    The two halves are independent here, which real paired openings are not.
    That understates the variance reduction pairing gives but does not affect
    whether the test holds its error rates, which is what these simulations
    are checking.
    """
    score = expected_score(elo)
    win = score - draw_rate / 2.0
    points = 0.0
    for _ in range(2):
        roll = rng.random()
        if roll < win:
            points += 1.0
        elif roll < win + draw_rate:
            points += 0.5
    return points


class FitTest(unittest.TestCase):
    """The constrained fit is the part everything else rests on."""

    def check(self, weights: list[float], mu: float) -> None:
        p = _fit_with_mean(weights, mu)
        self.assertAlmostEqual(sum(p), 1.0, places=9, msg="must be a distribution")
        mean = sum(a * x for a, x in zip(p, PAIR_VALUES))
        self.assertAlmostEqual(mean, mu, places=7, msg="must have the required mean")
        for a in p:
            self.assertGreaterEqual(a, 0.0)

    def test_hits_the_requested_mean(self) -> None:
        weights = [0.05, 0.15, 0.55, 0.18, 0.07]
        for mu in (0.30, 0.45, 0.50, 0.505, 0.62, 0.80):
            with self.subTest(mu=mu):
                self.check(weights, mu)

    def test_leaves_a_matching_distribution_alone(self) -> None:
        # Asking for the mean the data already has must return the data.
        weights = [0.1, 0.2, 0.4, 0.2, 0.1]
        p = _fit_with_mean(weights, 0.5)
        for a, w in zip(p, weights):
            self.assertAlmostEqual(a, w, places=9)

    def test_survives_a_lopsided_sample(self) -> None:
        # Almost all draws, which is what the first pairs of a quiet match
        # look like and where a naive solver divides by zero.
        self.check([1e-3, 1e-3, 0.999, 1e-3, 1e-3], 0.5072)


class PentanomialTest(unittest.TestCase):
    def test_counts_and_score(self) -> None:
        p = Pentanomial()
        for points in (2.0, 2.0, 1.0, 1.0, 1.0, 0.0):
            p.add(points)
        self.assertEqual(p.counts, [1, 0, 3, 0, 2])
        self.assertEqual(p.pairs, 6)
        self.assertEqual(p.games, 12)
        # 2+2+1+1+1+0 = 7 points of 12 games.
        self.assertAlmostEqual(p.score, 7.0 / 12.0)

    def test_rejects_impossible_pair_scores(self) -> None:
        p = Pentanomial()
        for bad in (-0.5, 2.5, 0.3):
            with self.assertRaises(ValueError):
                p.add(bad)

    def test_pairing_beats_unpaired_variance(self) -> None:
        """The reason the whole module exists, stated as a test.

        Given the same games, the variance of the mean computed over pairs
        must be no worse than over individual games. Correlated pairs make it
        strictly better; here they are built to be strongly correlated, which
        is what a balanced opening book produces.
        """
        rng = random.Random(7)
        penta = Pentanomial()
        game_scores: list[float] = []

        for _ in range(4000):
            # A correlated pair: a decisive opening tends to be decisive both
            # ways round, which is exactly the correlation pairing exploits.
            if rng.random() < 0.7:
                points, halves = 1.0, [0.5, 0.5]
            else:
                a = rng.choice([0.0, 1.0])
                points, halves = 1.0, [a, 1.0 - a]
            penta.add(points)
            game_scores.extend(halves)

        mean = sum(game_scores) / len(game_scores)
        game_var = sum((x - mean) ** 2 for x in game_scores) / len(game_scores)

        var_of_mean_paired = penta.variance / penta.pairs
        var_of_mean_unpaired = game_var / len(game_scores)

        self.assertLess(var_of_mean_paired, var_of_mean_unpaired)

    def test_elo_interval_is_never_a_bare_estimate(self) -> None:
        p = Pentanomial([2, 10, 60, 20, 8])
        elo = p.elo()
        assert elo is not None
        self.assertGreater(elo.margin, 0.0)
        self.assertLess(elo.lower, elo.estimate)
        self.assertGreater(elo.upper, elo.estimate)
        self.assertIn("+/-", str(elo))

    def test_no_interval_without_spread(self) -> None:
        # Every pair drawn: the point estimate is 0 Elo and the interval is
        # unbounded. Reporting "+0 +/- 0" would be a lie.
        self.assertIsNone(Pentanomial([0, 0, 50, 0, 0]).elo())

    def test_elo_round_trip(self) -> None:
        for elo in (-400.0, -50.0, 0.0, 12.5, 300.0):
            self.assertAlmostEqual(elo_from_score(expected_score(elo)), elo, places=6)


class LlrTest(unittest.TestCase):
    def setUp(self) -> None:
        self.sprt = Sprt(elo0=0.0, elo1=5.0)

    def test_bounds(self) -> None:
        self.assertAlmostEqual(self.sprt.upper_bound, math.log(0.95 / 0.05), places=9)
        self.assertAlmostEqual(self.sprt.lower_bound, math.log(0.05 / 0.95), places=9)

    def test_no_data_no_opinion(self) -> None:
        self.assertEqual(self.sprt.llr(Pentanomial()), 0.0)
        self.assertEqual(self.sprt.status(Pentanomial()).verdict, "continue")

    def test_sign_follows_the_evidence(self) -> None:
        winning = Pentanomial([1, 20, 300, 60, 5])
        losing = Pentanomial([5, 60, 300, 20, 1])
        self.assertGreater(self.sprt.llr(winning), 0.0)
        self.assertLess(self.sprt.llr(losing), 0.0)

    def test_monotone_in_the_score(self) -> None:
        previous = -math.inf
        for extra in range(0, 60, 10):
            penta = Pentanomial([10, 40, 400, 40 + extra, 10])
            value = self.sprt.llr(penta)
            self.assertGreater(value, previous)
            previous = value

    def test_grows_with_evidence(self) -> None:
        """The same score, more pairs: further from zero, not the same distance."""
        small = Pentanomial([2, 8, 60, 16, 4])
        large = Pentanomial([20, 80, 600, 160, 40])
        self.assertGreater(abs(self.sprt.llr(large)), 4.0 * abs(self.sprt.llr(small)))

    def test_simplification_bounds_pass_a_neutral_patch(self) -> None:
        """[-3, 1] must accept a patch measured at dead level."""
        sprt = Sprt(elo0=-3.0, elo1=1.0)
        neutral = Pentanomial([30, 300, 3000, 300, 30])
        self.assertGreater(sprt.llr(neutral), 0.0)

    def test_decides_eventually(self) -> None:
        # A patch this strong should not need many pairs.
        penta = Pentanomial()
        rng = random.Random(1)
        for _ in range(20000):
            penta.add(simulate_pair(rng, elo=30.0, draw_rate=0.7))
            if self.sprt.status(penta).decided:
                break
        status = self.sprt.status(penta)
        self.assertEqual(status.verdict, "accepted")
        self.assertLess(penta.pairs, 20000)


@unittest.skipUnless(SLOW, "run with --slow")
class ErrorRateTest(unittest.TestCase):
    """Does the test actually hold the error rates it advertises?

    This is the only test here that could catch a plausible-but-wrong LLR.
    Everything above checks that the number moves sensibly; these check that
    the number *means* what the bounds assume it means.
    """

    TRIALS = 1000
    MAX_PAIRS = 60000

    def run_trials(self, true_elo: float, sprt: Sprt, seed: int) -> tuple[int, int, int]:
        rng = random.Random(seed)
        accepted = rejected = undecided = 0

        for _ in range(self.TRIALS):
            penta = Pentanomial()
            verdict = "continue"
            for _ in range(self.MAX_PAIRS):
                penta.add(simulate_pair(rng, true_elo, draw_rate=0.7))
                if penta.pairs % 20:
                    continue
                verdict = sprt.status(penta).verdict
                if verdict != "continue":
                    break

            if verdict == "accepted":
                accepted += 1
            elif verdict == "rejected":
                rejected += 1
            else:
                undecided += 1

        return accepted, rejected, undecided

    def test_false_positive_rate_near_alpha(self) -> None:
        """With the patch truly at elo0, passing is a type-I error."""
        sprt = Sprt(elo0=0.0, elo1=5.0, alpha=0.05, beta=0.05)
        accepted, _, undecided = self.run_trials(0.0, sprt, seed=11)
        rate = accepted / self.TRIALS
        print(f"\n  type I: {rate:.3f} (alpha 0.05, {undecided} undecided)")
        # The SPRT's error rates are conservative bounds, not equalities --
        # Wald's inequality allows less error than advertised, never more.
        self.assertLess(rate, 0.075)

    def test_false_negative_rate_near_beta(self) -> None:
        """With the patch truly at elo1, failing is a type-II error."""
        sprt = Sprt(elo0=0.0, elo1=5.0, alpha=0.05, beta=0.05)
        _, rejected, undecided = self.run_trials(5.0, sprt, seed=23)
        rate = rejected / self.TRIALS
        print(f"  type II: {rate:.3f} (beta 0.05, {undecided} undecided)")
        self.assertLess(rate, 0.075)

    def test_elo_interval_covers_the_truth(self) -> None:
        """A 95% interval should miss about one time in twenty, not more."""
        rng = random.Random(5)
        true_elo = 12.0
        misses = 0
        trials = 600

        for _ in range(trials):
            penta = Pentanomial()
            for _ in range(500):
                penta.add(simulate_pair(rng, true_elo, draw_rate=0.7))
            elo = penta.elo()
            assert elo is not None
            if not (elo.lower <= true_elo <= elo.upper):
                misses += 1

        rate = misses / trials
        print(f"  interval misses: {rate:.3f} (nominal 0.05)")
        self.assertLess(rate, 0.09)


if __name__ == "__main__":
    unittest.main(argv=[a for a in sys.argv if a != "--slow"], verbosity=2)
