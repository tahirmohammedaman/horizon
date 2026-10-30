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

import json
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from horizon_testing import (  # noqa: E402
    Adjudication,
    Engine,
    EngineDied,
    GameRecord,
    IllegalMove,
    MatchResult,
    OptionRefused,
    PairResult,
    Pentanomial,
    Ply,
    PoolConfig,
    ProtocolError,
    Store,
    book,
    play_game,
    play_pair,
    run_pairs,
    worker,
)
from horizon_testing.gamelog import GameLog  # noqa: E402

ENGINE = sys.argv[1] if len(sys.argv) > 1 else str(HERE.parent / "build" / "Release" / "horizon")
BROKEN = str(HERE / "misbehaving_engine.py")
SCRIPTED = str(HERE / "scripted_score_engine.py")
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


def plies(white: list, black: list) -> list[Ply]:
    """Alternating plies, White first, each `cp` or ("mate", n) or None.

    Only the side-to-move field of the FEN matters to adjudication.
    """
    out = []
    for w, b in zip(white, black):
        for side, value in (("w", w), ("b", b)):
            mate = value[1] if isinstance(value, tuple) else None
            score = None if isinstance(value, tuple) else value
            out.append(Ply("a2a3", f"8/8/8/8/8/8/8/8 {side} - - 0 1", score, mate, 1))
    return out


NET = HERE.parent / "nets" / "gen2" / "final.hnn"


class OptionTest(unittest.TestCase):
    """A refused option stops the run (G13: `EvalMode=NNUE` before `EvalFile`
    left HorizonNN on the Classic eval for half a scout, and nothing said so)."""

    def refused(self, command, options: dict[str, str]) -> str:
        with self.assertRaises(OptionRefused) as caught:
            Engine(command, name="refusing", options=options)
        return str(caught.exception)

    @unittest.skipUnless(NET.exists(), f"needs {NET}")
    def test_net_then_mode_plays_nnue(self) -> None:
        engine = Engine(ENGINE, name="nn", options={"EvalFile": str(NET), "EvalMode": "NNUE"})
        try:
            self.assertIn("info string eval NNUE net", engine.transcript())
            self.assertTrue(engine.analyse([], FAST).best)
        finally:
            engine.quit()

    @unittest.skipUnless(NET.exists(), f"needs {NET}")
    def test_mode_then_net_is_refused_not_played_as_classic(self) -> None:
        message = self.refused(ENGINE, {"EvalMode": "NNUE", "EvalFile": str(NET)})
        self.assertIn("EvalMode=NNUE", message)
        self.assertIn("needs a net", message)

    @unittest.skipUnless(NET.exists(), f"needs {NET}")
    def test_a_refused_start_stops_the_pool(self) -> None:
        config = PoolConfig(engine_a=ENGINE, engine_b=ENGINE, go=FAST,
                            options_a={"EvalMode": "NNUE", "EvalFile": str(NET)})
        with self.assertRaises(EngineDied) as caught:
            run_pairs(config, openings(2), concurrency=2)
        self.assertIn("needs a net", str(caught.exception))

    def test_unknown_option_is_refused(self) -> None:
        self.assertIn("unknown option: Bogus", self.refused(ENGINE, {"Bogus": "1"}))

    def test_missing_net_is_refused(self) -> None:
        self.assertIn("could not open", self.refused(ENGINE, {"EvalFile": "no/such.hnn"}))

    def test_bad_value_is_refused(self) -> None:
        self.assertIn("Hash needs a size", self.refused(ENGINE, {"Hash": "lots"}))
        self.assertIn("Classic or NNUE", self.refused(ENGINE, {"EvalMode": "Fast"}))

    def test_an_unconfirmed_eval_mode_is_refused(self) -> None:
        """An engine that takes `EvalMode` in silence may not have switched."""
        self.assertIn("no 'info string eval NNUE'",
                      self.refused([BROKEN, "honest"], {"EvalMode": "NNUE"}))

    def test_accepted_options_pass(self) -> None:
        engine = Engine(ENGINE, name="ok", options={"Hash": "16", "Threads": "1",
                                                    "EvalMode": "Classic"})
        engine.quit()


class SummaryTest(unittest.TestCase):
    def test_a_win_and_a_loss_are_not_two_draws(self) -> None:
        """The pentanomial merges a win-and-loss pair with a double draw; the
        summary's game line must count the games themselves (G14: row 58
        said Classic won 15 of 1000, and the file says 29)."""
        result = MatchResult()
        # Two pairs where each side won with White: A +2 =0 -2.
        for results in (("1-0", "1-0"), ("1-0", "1-0")):
            pair = PairResult(points=0.0, games=2)
            for white, outcome in zip(("A", "B"), results):
                record = GameRecord(white=white, black="B" if white == "A" else "A", opening=[])
                record.result = outcome
                pair.records.append(record)
                pair.points += 0.5 if outcome == "1/2-1/2" else float(
                    (outcome == "1-0") == (white == "A"))
            result.add(pair)

        self.assertEqual((result.wins, result.draws, result.losses), (2, 0, 2))
        self.assertEqual(result.penta.trinomial(), (1, 1, 2), "the lossy recovery: +1 =2 -1")
        self.assertIn("A +2 =0 -2", result.summary())


class StopTest(unittest.TestCase):
    def test_stopping_early_exits_promptly(self) -> None:
        """G11's SPRT took two minutes to exit after its last game.

        Workers still playing when the run stops finish their pair and put
        it on the results queue, and a process cannot exit while its queue
        holds data nobody reads; joined one by one with a timeout each, the
        pool sat out every timeout in turn.
        """
        config = PoolConfig(engine_a=ENGINE, engine_b=ENGINE, go="go nodes 20000")
        started = time.monotonic()
        result = run_pairs(config, openings(64), concurrency=8, should_stop=lambda r: True)
        elapsed = time.monotonic() - started

        self.assertEqual(result.penta.pairs, 1)
        self.assertLess(elapsed, 20.0)


class AdjudicationRuleTest(unittest.TestCase):
    """The rules on their own, on scripted scores (D44). Scores are each
    engine's own view, so a White win is White +, Black -."""

    rules = Adjudication()

    def test_resign_needs_five_moves_from_both(self) -> None:
        self.assertEqual(self.rules.verdict(plies([1200] * 5, [-1200] * 5), 30),
                         ("1-0", "adjudicated resign"))
        self.assertIsNone(self.rules.verdict(plies([1200] * 4, [-1200] * 4), 30))
        self.assertEqual(self.rules.verdict(plies([-1000] * 5, [1000] * 5), 30),
                         ("0-1", "adjudicated resign"))

    def test_resign_needs_both_engines_to_agree(self) -> None:
        # Both think they are winning: no one resigns.
        self.assertIsNone(self.rules.verdict(plies([1200] * 5, [1200] * 5), 30))
        # The loser saw one move where it was only -999.
        self.assertIsNone(self.rules.verdict(plies([1200] * 5, [-1200] * 4 + [-999]), 30))
        # An old disagreement no longer counts once five agreeing moves follow.
        self.assertEqual(self.rules.verdict(plies([0] + [1200] * 5, [0] + [-1200] * 5), 30),
                         ("1-0", "adjudicated resign"))

    def test_mate_scores_are_decisive(self) -> None:
        self.assertEqual(
            self.rules.verdict(plies([1500, 2000, ("mate", 5), ("mate", 4), ("mate", 3)],
                                     [-1500, -2000, ("mate", -5), ("mate", -4), ("mate", -3)]), 30),
            ("1-0", "adjudicated resign"))
        # A mate against the mover is a loss for the mover.
        self.assertEqual(self.rules.verdict(plies([("mate", -2)] * 5, [("mate", 2)] * 5), 30),
                         ("0-1", "adjudicated resign"))

    def test_draw_needs_eight_level_moves_after_move_40(self) -> None:
        level = plies([5, -10, 0, 10, 3, 0, -1, 2], [0, 0, 10, -10, 4, 0, 0, 0])
        self.assertEqual(self.rules.verdict(level, 80), ("1/2-1/2", "adjudicated draw"))
        self.assertIsNone(self.rules.verdict(level, 79), "not before move 40 is complete")
        self.assertIsNone(self.rules.verdict(level[1:], 80), "seven moves are not eight")
        self.assertIsNone(self.rules.verdict(plies([0] * 7 + [11], [0] * 8), 80))
        self.assertIsNone(self.rules.verdict(plies([0] * 8, [0] * 7 + [("mate", 9)]), 80))

    def test_a_missing_score_breaks_both_streaks(self) -> None:
        self.assertIsNone(self.rules.verdict(plies([1200] * 4 + [None], [-1200] * 5), 30))
        self.assertIsNone(self.rules.verdict(plies([0] * 8, [None] + [0] * 7), 90))


class AdjudicationGameTest(unittest.TestCase):
    """Adjudication in real games: the real engine's moves, scripted scores."""

    def setUp(self) -> None:
        self.referee = Engine(ENGINE, name="referee")
        self.opening = openings(1)[0]

    def tearDown(self) -> None:
        self.referee.quit()

    def scripted(self, mode: str) -> Engine:
        return Engine([sys.executable, SCRIPTED, ENGINE, mode], name=mode)

    def test_agreed_resign_ends_both_games_for_the_winner(self) -> None:
        a, b = self.scripted("cp:1200"), self.scripted("cp:-1200")
        try:
            pair = play_pair(a, b, self.opening, self.referee, FAST, Adjudication())
        finally:
            a.quit()
            b.quit()

        self.assertTrue(pair.complete, pair.failures)
        self.assertEqual(pair.points, 2.0, "A claimed the win in both games and B agreed")
        self.assertEqual([r.result for r in pair.records], ["1-0", "0-1"])
        for record in pair.records:
            self.assertEqual(record.reason, "adjudicated resign")
            self.assertEqual(len(record.plies), 10, "five moves each, then the verdict")
            moves = record.opening + [p.move for p in record.plies]
            self.assertEqual(record.final_fen, self.referee.status(moves).fen)

    def test_level_scores_draw_at_move_40_and_not_before(self) -> None:
        a, b = self.scripted("cp:0"), self.scripted("cp:0")
        record = GameRecord(white="A", black="B", opening=list(self.opening))
        try:
            result, reason = play_game(a, b, self.opening, self.referee, FAST, record,
                                       Adjudication())
        finally:
            a.quit()
            b.quit()

        self.assertEqual((result, reason), ("1/2-1/2", "adjudicated draw"))
        self.assertEqual(len(self.opening) + len(record.plies), 80)

    def test_off_by_default(self) -> None:
        """Without the flag the scripted scores change nothing: the game is the
        engine's own self-play game, move for move."""
        a, b = self.scripted("cp:1200"), self.scripted("cp:-1200")
        real_a, real_b = Engine(ENGINE, name="A"), Engine(ENGINE, name="B")
        scripted, real = (GameRecord(white="A", black="B", opening=list(self.opening))
                          for _ in range(2))
        try:
            play_game(a, b, self.opening, self.referee, FAST, scripted)
            play_game(real_a, real_b, self.opening, self.referee, FAST, real)
        finally:
            for engine in (a, b, real_a, real_b):
                engine.quit()

        self.assertNotIn("adjudicated", scripted.reason)
        self.assertEqual([p.move for p in scripted.plies], [p.move for p in real.plies])

    def test_game_log_carries_the_flag_and_the_sprt(self) -> None:
        """What `run_sprt.py --games` writes, read back by the viewer."""
        import watch_match

        config = PoolConfig(engine_a=(sys.executable, SCRIPTED, ENGINE, "cp:1200"),
                            engine_b=(sys.executable, SCRIPTED, ENGINE, "cp:-1200"),
                            go=FAST, referee_path=ENGINE, adjudication=Adjudication())
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "games.jsonl"
            log = GameLog(path, "new", "old", go=FAST, pairs=0, adjudicate=True,
                          sprt={"elo0": 0.0, "elo1": 5.0, "alpha": 0.05, "beta": 0.05})
            result = run_pairs(config, openings(3), concurrency=2, on_games=log.on_games)
            log.close(result.summary(), verdict="continue", llr=0.0)

            rows = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]

        self.assertEqual(rows[0]["type"], "match")
        self.assertTrue(rows[0]["adjudicate"])
        games = [r for r in rows if r["type"] == "game"]
        self.assertEqual(len(games), 6)
        self.assertTrue(all(g["reason"] == "adjudicated resign" for g in games))
        self.assertEqual(rows[-1]["type"], "end")

        match = watch_match.Match()
        for row in rows:
            match.add(row)
        self.assertEqual(match.wins, 6)
        self.assertEqual(match.penta.counts, [0, 0, 0, 0, 3])
        self.assertIn("LLR", watch_match.score_line(match))


class ClockTest(unittest.TestCase):
    """A real clock (`--tc`), for matches against engines calibrated on one,
    such as Stockfish's UCI_Elo (D50). Fixed nodes and movetime never used
    the engine's own time management; this does."""

    def test_tc_becomes_a_clock_go_string(self) -> None:
        import argparse

        from horizon_testing import cli
        from horizon_testing.match import parse_clock

        args = argparse.Namespace(tc="60+0.6", movetime=None, depth=None, nodes=None)
        self.assertEqual(cli.go_command(args), "clock 60000+600")
        self.assertEqual(parse_clock("clock 60000+600"), (60000, 600))
        self.assertEqual(parse_clock("clock 5000"), (5000, 0))
        self.assertIsNone(parse_clock(FAST))

    def test_only_the_main_line_score_counts(self) -> None:
        """Stockfish at a limited strength reports four lines; the last
        one's score is not the move it plays."""
        engine = Engine([BROKEN, "multipv"], name="multipv")
        try:
            analysis = engine.analyse([], FAST)
        finally:
            engine.quit()
        self.assertEqual(analysis.score, 37)

    def test_a_late_move_loses_on_time(self) -> None:
        slow = Engine([BROKEN, "slow"], name="slow")
        good = Engine(ENGINE, name="good")
        referee = Engine(ENGINE, name="referee")
        record = GameRecord(white="A", black="B", opening=[])
        try:
            result = play_game(slow, good, [], referee, "clock 100+0", record)
        finally:
            for engine in (slow, good, referee):
                engine.quit()
        self.assertEqual(result, ("0-1", "time forfeit"))
        self.assertEqual(record.plies, [], "the late move is not played")

    def test_each_side_is_charged_its_own_time(self) -> None:
        """A real game on a 1 s + 10 ms clock: the engine manages its time,
        nobody flags, and each move's time is recorded."""
        a, b, referee = Engine(ENGINE, name="A"), Engine(ENGINE, name="B"), Engine(ENGINE)
        opening = openings(1)[0]
        record = GameRecord(white="A", black="B", opening=list(opening))
        try:
            result, reason = play_game(a, b, opening, referee, "clock 1000+10", record)
            transcript = a.transcript()
        finally:
            for engine in (a, b, referee):
                engine.quit()

        self.assertNotEqual(reason, "time forfeit")
        self.assertIn("go wtime", transcript)
        self.assertTrue(all(p.ms is not None and p.ms >= 0 for p in record.plies))
        for parity in (0, 1):
            mine = [p.ms for p in record.plies[parity::2]]
            self.assertLessEqual(sum(mine), 1000 + 10 * len(mine))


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
