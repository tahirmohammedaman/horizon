#!/usr/bin/env python3
"""Tests for the match harness, run against real engine processes.

    testing/test_harness.py [path/to/horizon]

Two kinds of test here. The first drives the real engine and checks
properties the harness depends on. The second drives `misbehaving_engine.py`
and checks that the harness *notices* -- because every detector in this
package exists to catch a bug that has already happened once, and a detector
nobody has fired is indistinguishable from one that is broken.
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from horizon_testing import (  # noqa: E402
    Engine,
    EngineDied,
    IllegalMove,
    Pentanomial,
    PoolConfig,
    ProtocolError,
    Store,
    book,
    play_pair,
    run_pairs,
    worker,
)

ENGINE = sys.argv[1] if len(sys.argv) > 1 else str(HERE.parent / "build" / "Release" / "horizon")
BROKEN = str(HERE / "misbehaving_engine.py")
FAST = "go nodes 3000"


def openings(count: int) -> list[list[str]]:
    return book.load(HERE / "books" / "balanced8.book")[:count]


class SelfPlayTest(unittest.TestCase):
    """The engine against itself, which has an exactly known answer."""

    def test_every_pair_is_a_draw_by_symmetry(self) -> None:
        """A deterministic engine against itself must score exactly 1 per pair.

        The two halves of a pair are the same game with the colours swapped,
        so whatever A wins as White it loses as Black. Every pair therefore
        lands in the middle pentanomial category, and any pair that does not
        means either the search is not deterministic or the runner has
        confused the two sides -- which is the failure a self-play sanity
        check is actually looking for.

        This is a sharper instrument than the score being near 50%. A colour
        bug that cost 30 Elo would still leave the score at 50% by symmetry;
        it could not leave every pair in the middle bucket.
        """
        referee = Engine(ENGINE, name="referee")
        a = Engine(ENGINE, name="A")
        b = Engine(ENGINE, name="B")

        penta = Pentanomial()
        try:
            for opening in openings(6):
                pair = play_pair(a, b, opening, referee, FAST)
                self.assertTrue(pair.complete, f"pair did not finish: {pair.failures}")
                penta.add(pair.points)
        finally:
            for engine in (a, b, referee):
                engine.quit()

        self.assertEqual(penta.counts, [0, 0, 6, 0, 0], f"not mirror-symmetric: {penta}")
        self.assertIsNone(penta.elo(), "an interval here would be a fabricated one")

    def test_records_replay_the_games(self) -> None:
        """A pair's game records must be the games that were played.

        Every recorded FEN is checked against the referee replaying the move
        list from the start, so a record that drifted by a ply, or filed a
        move under the wrong position, fails here rather than in a viewer.
        """
        referee = Engine(ENGINE, name="referee")
        a = Engine(ENGINE, name="A")
        b = Engine(ENGINE, name="B")

        try:
            opening = openings(1)[0]
            pair = play_pair(a, b, opening, referee, FAST)
            self.assertTrue(pair.complete, f"pair did not finish: {pair.failures}")
            self.assertEqual([(r.white, r.black) for r in pair.records], [("A", "B"), ("B", "A")])

            for record in pair.records:
                moves = list(record.opening)
                for ply in record.plies:
                    self.assertEqual(ply.fen, referee.status(moves).fen)
                    self.assertTrue(ply.score is not None or ply.mate is not None)
                    self.assertGreater(ply.depth, 0)
                    moves.append(ply.move)
                self.assertEqual(record.final_fen, referee.status(moves).fen)
                self.assertIn(record.result, ("1-0", "0-1", "1/2-1/2"))
                self.assertTrue(record.reason)

            # The engine against itself plays the same game from both sides.
            first, second = ([p.move for p in r.plies] for r in pair.records)
            self.assertEqual(first, second)
        finally:
            for engine in (a, b, referee):
                engine.quit()

    def test_pool_agrees_with_itself_across_workers(self) -> None:
        """Splitting the same openings over more workers must not change the result.

        Games are played in different processes and land in a different
        order, so this is the check that nothing in the pool leaks state
        between pairs or depends on completion order.
        """
        config = PoolConfig(engine_a=ENGINE, engine_b=ENGINE, go=FAST)
        lines = openings(8)

        one = run_pairs(config, lines, concurrency=1)
        many = run_pairs(config, lines, concurrency=4)

        self.assertEqual(one.penta.counts, many.penta.counts)
        self.assertEqual(one.endings, many.endings)
        self.assertTrue(one.clean and many.clean)


class DetectionTest(unittest.TestCase):
    """Does the harness actually catch what it says it catches?"""

    def setUp(self) -> None:
        self.referee = Engine(ENGINE, name="referee")
        self.opening = openings(1)[0]

    def tearDown(self) -> None:
        self.referee.quit()

    def broken(self, mode: str) -> Engine:
        return Engine([BROKEN, mode], name=mode)

    def test_illegal_move_is_caught(self) -> None:
        bad = self.broken("illegal")
        good = Engine(ENGINE, name="good")
        try:
            with self.assertRaises(IllegalMove) as caught:
                from horizon_testing import play_game

                play_game(bad, good, self.opening, self.referee, FAST)
        finally:
            bad.quit()
            good.quit()

        message = str(caught.exception)
        self.assertIn("a1a1", message)
        self.assertIn("legal:", message, "the legal moves must be in the report")
        self.assertIn("moves:", message, "the game must be replayable from the report")

    def test_duplicate_bestmove_is_caught(self) -> None:
        """The two-threads-on-one-stream bug, reproduced on demand.

        Without this check the second `bestmove` is read as the answer to the
        next `go`, and the engine plays every move two plies late until a
        stale move happens to be illegal -- hundreds of games later, with
        nothing pointing at the cause.
        """
        bad = self.broken("duplicate")
        try:
            with self.assertRaises(ProtocolError) as caught:
                bad.best_move([], FAST)
                bad.best_move([], FAST)
        finally:
            bad.quit()

        self.assertIn("two bestmove lines", str(caught.exception))

    def test_crash_is_caught_and_named(self) -> None:
        bad = self.broken("crash")
        try:
            with self.assertRaises(EngineDied) as caught:
                for _ in range(3):
                    bad.best_move([], FAST)
        finally:
            bad.quit()

        self.assertIn("exited with status 1", str(caught.exception))

    def test_a_crashing_worker_is_reported_not_swallowed(self) -> None:
        """A dead engine must surface as a crash, not as a lost game."""
        config = PoolConfig(
            engine_a=(BROKEN, "crash"), engine_b=ENGINE, go=FAST, referee_path=ENGINE
        )

        result = run_pairs(config, openings(2), concurrency=1)

        self.assertFalse(result.clean, "a broken engine must not produce a clean result")
        self.assertEqual(result.penta.pairs, 0, "a failed pair is not an observation")


class BookTest(unittest.TestCase):
    def test_round_trip(self) -> None:
        lines = [["e2e4", "e7e5"], ["d2d4", "d7d5", "c2c4"]]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "t.book"
            book.save(path, lines, header="a test")
            self.assertEqual(book.load(path), lines)

    def test_screening_rejects_unbalanced_lines(self) -> None:
        """The screen must actually reject things, or it is decoration."""
        referee = Engine(ENGINE, name="book")
        try:
            lines, stats = book.generate(referee, count=12, plies=8, max_score=50,
                                         screen="go depth 6", seed=3)
        finally:
            referee.quit()

        self.assertEqual(len(lines), 12)
        self.assertTrue(all(len(line) == 8 for line in lines))
        self.assertGreater(stats.rejected_score, 0, "a random 8-ply walk is often lost already")


class StoreTest(unittest.TestCase):
    """The queue. Only one operation here can corrupt a result rather than
    merely fail, and it gets the long test."""

    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.dir.name) / "q.db")

    def tearDown(self) -> None:
        self.store.close()
        self.dir.cleanup()

    def queue(self, **kwargs) -> int:
        defaults = dict(engine_a="a", engine_b="b", go="go nodes 1", max_pairs=100)
        return self.store.create_test(**{**defaults, **kwargs})

    def test_claims_never_overlap(self) -> None:
        """Two workers asking at the same instant must get disjoint pairs.

        If they do not, the same opening is played twice and counted twice,
        and the test reaches a decision on evidence it does not have. Every
        other race in this package costs time; this one costs correctness,
        which is why claiming is the one operation done inside an immediate
        transaction.
        """
        import threading

        test_id = self.queue(max_pairs=600)
        claimed: list[range] = []
        lock = threading.Lock()

        def grab() -> None:
            # A separate connection per thread, which is what separate
            # worker processes would have.
            store = Store(self.store.path)
            try:
                while True:
                    got = store.claim(7)
                    if got is None:
                        return
                    with lock:
                        claimed.append(got[1])
            finally:
                store.close()

        threads = [threading.Thread(target=grab) for _ in range(6)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

        indices = [i for span in claimed for i in span]
        self.assertEqual(len(indices), len(set(indices)), "a pair was handed out twice")
        self.assertEqual(sorted(indices), list(range(600)), "pairs were lost or invented")

    def test_priority_and_exhaustion(self) -> None:
        low = self.queue(max_pairs=4, note="low")
        high = self.queue(max_pairs=4, note="high", priority=5)

        first, _ = self.store.claim(4)
        self.assertEqual(first.id, high, "priority must be honoured")

        second, _ = self.store.claim(4)
        self.assertEqual(second.id, low)

        self.assertIsNone(self.store.claim(1), "an exhausted queue offers nothing")

    def test_released_work_is_offered_again(self) -> None:
        test_id = self.queue(max_pairs=10)
        _, span = self.store.claim(10)
        self.assertEqual(span, range(0, 10))

        self.store.release(test_id, range(3, 10))
        _, again = self.store.claim(10)
        self.assertEqual(again, range(3, 10))

    def test_results_ignore_failed_pairs(self) -> None:
        """Half a pair is not an observation.

        Counting a pair whose second game crashed would bias the result
        towards whichever engine did not crash, which is precisely backwards.
        """
        test_id = self.queue()
        self.store.record_pair(test_id, 0, points=1.5, games=2)
        self.store.record_pair(test_id, 1, points=0.5, games=1, crashes=1)
        self.store.record_pair(test_id, 2, points=1.0, games=1, illegal=1)

        penta, illegal, crashes, _ = self.store.results(test_id)
        self.assertEqual(penta.pairs, 1)
        self.assertEqual(penta.counts, [0, 0, 0, 1, 0])
        self.assertEqual((illegal, crashes), (1, 1))

    def test_openings_are_the_same_for_every_worker(self) -> None:
        """Workers must agree about which opening an index names."""
        path = HERE / "books" / "balanced8.book"
        first = book.openings_for(path, 42, range(10, 20))
        second = book.openings_for(path, 42, range(10, 20))
        other = book.openings_for(path, 43, range(10, 20))

        self.assertEqual(first, second)
        self.assertNotEqual(first, other, "two tests should not march through the book in step")

    def test_book_wraps_past_its_length(self) -> None:
        path = HERE / "books" / "balanced8.book"
        size = len(book.load(path))
        wrapped = book.openings_for(path, 1, [0, size, 2 * size])
        self.assertEqual(wrapped[0], wrapped[1])
        self.assertEqual(wrapped[0], wrapped[2])


class WorkerTest(unittest.TestCase):
    """The worker, driving the real engine through the real store."""

    def test_a_queued_test_runs_to_its_budget_and_finishes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            store = Store(Path(tmp) / "q.db")
            try:
                test_id = store.create_test(
                    engine_a=ENGINE, engine_b=ENGINE, go=FAST, max_pairs=6,
                    book=str(HERE / "books" / "balanced8.book"),
                )

                worker.serve(store, concurrency=2, once=True, poll_seconds=0.1)

                test = store.get_test(test_id)
                self.assertEqual(test.state, "finished")
                self.assertEqual(test.verdict, "no decision")

                penta, illegal, crashes, _ = store.results(test_id)
                self.assertEqual(penta.pairs, 6)
                self.assertEqual((illegal, crashes), (0, 0))
                self.assertEqual(
                    penta.counts, [0, 0, 6, 0, 0],
                    "self-play must be mirror-symmetric however the work was divided",
                )
            finally:
                store.close()


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1], verbosity=2)
