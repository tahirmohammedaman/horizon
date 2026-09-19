// Staged move ordering.
//
// Two properties matter and neither is about strength. First, the picker must
// yield exactly the legal moves, once each: a duplicate means a move is
// searched twice and the node count silently doubles; a missing one means the
// engine cannot play it at all. Second, the stages must come out in order,
// because that ordering is the whole reason for the machinery.

#include "horizon/movepick.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "horizon/history.h"
#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/position.h"
#include "horizon/random.h"

using namespace horizon;

namespace {

const char* const POSITIONS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",
    "4k3/8/8/8/8/8/4R3/4K3 b - - 0 1",    // in check
    "8/8/2k5/5q2/5n2/8/5K2/8 b - - 0 1",  // double check
};

// Everything the picker yielded, in order, filtered to legal moves.
std::vector<Move> pick_all(MovePicker& mp, const Position& pos) {
    std::vector<Move> out;
    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move())
        if (pos.legal(m)) out.push_back(m);
    return out;
}

std::vector<std::string> as_uci(const std::vector<Move>& moves) {
    std::vector<std::string> out;
    for (Move m : moves) out.push_back(move_to_uci(m, true));
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> legal_uci(const Position& pos) {
    std::vector<Move> moves;
    for (const ExtMove& em : MoveList<LEGAL>(pos)) moves.push_back(em.move);
    return as_uci(moves);
}

}  // namespace

TEST_CASE("the main picker yields every legal move exactly once") {
    ButterflyHistory history;
    CaptureHistory captures;
    PRNG rng(31337ULL);

    for (const char* fen : POSITIONS) {
        CAPTURE(std::string(fen));
        Position pos(fen);

        const MoveList<LEGAL> legal(pos);

        // Try it with no hints, and with each legal move in turn used as the
        // transposition-table move -- that is the path where a duplicate is
        // most likely, because the TT move is also generated normally.
        std::vector<Move> hints{Move::none()};
        for (const ExtMove& em : legal) hints.push_back(em.move);

        for (Move ttMove : hints) {
            CAPTURE(move_to_uci(ttMove, true));

            Killers killers;
            // Killers and a counter-move that are themselves legal moves, to
            // exercise the stages that could emit them a second time.
            if (legal.size() > 2) {
                killers.update(legal.begin()[1].move);
                killers.update(legal.begin()[2].move);
            }
            const Move counter = legal.size() > 3 ? legal.begin()[3].move : Move::none();

            MovePicker mp(pos, ttMove, history, captures, ContinuationRows{}, killers, counter);
            const std::vector<Move> picked = pick_all(mp, pos);

            CHECK(as_uci(picked) == legal_uci(pos));
        }

        // And with a garbage TT move, which is what a hash collision produces.
        for (int i = 0; i < 50; ++i) {
            const Move junk = Move(std::uint16_t(rng.rand<std::uint64_t>() & 0xFFFF));

            MovePicker mp(pos, junk, history, captures, ContinuationRows{}, Killers{},
                          Move::none());
            CHECK(as_uci(pick_all(mp, pos)) == legal_uci(pos));
        }
    }
}

TEST_CASE("the quiescence picker yields captures and promotions, and every evasion in check") {
    ButterflyHistory history;
    CaptureHistory captures;

    for (const char* fen : POSITIONS) {
        CAPTURE(std::string(fen));
        Position pos(fen);

        MovePicker mp(pos, Move::none(), history, captures);
        const std::vector<Move> picked = pick_all(mp, pos);

        if (pos.checkers()) {
            // In check there is nothing quiet about any move: all of them.
            CHECK(as_uci(picked) == legal_uci(pos));
            continue;
        }

        // Out of check: a subset of the noisy moves. Losing captures are
        // dropped by SEE, so this is containment rather than equality.
        for (Move m : picked) {
            CAPTURE(move_to_uci(m, true));
            CHECK(pos.capture_stage(m));
        }

        // No duplicates.
        std::vector<std::string> uci = as_uci(picked);
        CHECK(std::unique(uci.begin(), uci.end()) == uci.end());

        // Every winning capture must be offered.
        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            if (!pos.capture(em.move) || em.move.type_of() != NORMAL) continue;
            if (!pos.see_ge(em.move, VALUE_ZERO)) continue;

            CAPTURE(move_to_uci(em.move, true));
            CHECK(std::find(picked.begin(), picked.end(), em.move) != picked.end());
        }
    }
}

TEST_CASE("stages come out in order") {
    // A position with a winning capture, a losing capture, and quiet moves.
    Position pos("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");

    ButterflyHistory history;
    CaptureHistory captures;
    Killers killers;
    const Move ttMove = uci_to_move(pos, "e1g1");
    REQUIRE(ttMove != Move::none());

    MovePicker mp(pos, ttMove, history, captures, ContinuationRows{}, killers, Move::none());

    std::vector<Move> picked;
    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) picked.push_back(m);

    REQUIRE(!picked.empty());
    CHECK(picked.front() == ttMove);

    // Find where the quiet moves start, and check that no winning capture
    // appears after it.
    std::size_t firstQuiet = picked.size();
    for (std::size_t i = 1; i < picked.size(); ++i)
        if (!pos.capture_stage(picked[i])) {
            firstQuiet = i;
            break;
        }

    for (std::size_t i = firstQuiet; i < picked.size(); ++i) {
        if (!pos.capture(picked[i])) continue;

        // Any capture after the quiets began must be one SEE rejected.
        CAPTURE(move_to_uci(picked[i], true));
        CHECK_FALSE(pos.see_ge(picked[i], VALUE_ZERO));
    }

    // Every capture before the quiets began must be one SEE accepted.
    for (std::size_t i = 1; i < firstQuiet; ++i) {
        CAPTURE(move_to_uci(picked[i], true));
        CHECK(pos.see_ge(picked[i], VALUE_ZERO));
    }
}

TEST_CASE("killers and the counter-move come before ordinary quiets") {
    Position pos("r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8");

    ButterflyHistory history;
    CaptureHistory captures;

    // Pick two quiet moves to promote, and one to leave alone.
    std::vector<Move> quiets;
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        if (!pos.capture_stage(em.move) && em.move.type_of() == NORMAL)
            quiets.push_back(em.move);

    REQUIRE(quiets.size() > 4);

    Killers killers;
    killers.update(quiets[quiets.size() - 1]);
    killers.update(quiets[quiets.size() - 2]);
    const Move counter = quiets[quiets.size() - 3];

    MovePicker mp(pos, Move::none(), history, captures, ContinuationRows{}, killers, counter);

    std::vector<Move> picked;
    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) picked.push_back(m);

    auto index_of = [&](Move m) {
        return std::size_t(std::find(picked.begin(), picked.end(), m) - picked.begin());
    };

    const std::size_t k1 = index_of(killers.first);
    const std::size_t k2 = index_of(killers.second);
    const std::size_t cm = index_of(counter);

    REQUIRE(k1 < picked.size());
    REQUIRE(k2 < picked.size());
    REQUIRE(cm < picked.size());

    CHECK(k1 < k2);
    CHECK(k2 < cm);

    // Every other quiet comes after all three.
    for (Move q : quiets) {
        if (q == killers.first || q == killers.second || q == counter) continue;
        CAPTURE(move_to_uci(q, true));
        CHECK(index_of(q) > cm);
    }
}

TEST_CASE("history ordering is respected among quiets") {
    Position pos("r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8");

    std::vector<Move> quiets;
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        if (!pos.capture_stage(em.move)) quiets.push_back(em.move);

    REQUIRE(quiets.size() > 3);

    ButterflyHistory history;
    CaptureHistory captures;
    const Move favourite = quiets.back();
    history(pos.side_to_move(), favourite) << ButterflyHistory::MAX;

    MovePicker mp(pos, Move::none(), history, captures, ContinuationRows{}, Killers{},
                  Move::none());

    std::vector<Move> picked;
    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) picked.push_back(m);

    // It should be the first quiet offered, whatever it was before.
    for (Move m : picked) {
        if (pos.capture_stage(m)) continue;
        CHECK(m == favourite);
        break;
    }
}

TEST_CASE("history saturates instead of running away") {
    ButterflyHistory history;
    CaptureHistory captures;
    const Move m(SQ_E2, SQ_E4);

    for (int i = 0; i < 10000; ++i) history(WHITE, m) << ButterflyHistory::MAX;
    CHECK(history(WHITE, m) <= ButterflyHistory::MAX);

    for (int i = 0; i < 10000; ++i) history(WHITE, m) << -ButterflyHistory::MAX;
    CHECK(history(WHITE, m) >= -ButterflyHistory::MAX);

    // And a different move is unaffected.
    CHECK(history(WHITE, Move(SQ_D2, SQ_D4)) == 0);
    CHECK(history(BLACK, m) == 0);
}

TEST_CASE("continuation history is keyed on the preceding move") {
    // The point of continuation history is that the same move can be good
    // after one sequence and bad after another. If the table did not
    // distinguish them it would just be a slower butterfly table.
    ContinuationHistory continuation;

    const Move reply(SQ_E7, SQ_E5);

    // "Good after white played a knight to f3."
    continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) << PieceToHistory::MAX;

    CHECK(continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) > 0);
    CHECK(continuation(W_PAWN, SQ_E4)(B_PAWN, SQ_E5) == 0);
    CHECK(continuation(W_KNIGHT, SQ_C3)(B_PAWN, SQ_E5) == 0);
    CHECK(continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_D5) == 0);

    (void)reply;

    continuation.clear();
    CHECK(continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) == 0);
}

TEST_CASE("capture history distinguishes what was taken") {
    // Two captures can have identical MVV-LVA and completely different track
    // records, which is exactly the gap this table fills.
    CaptureHistory captures;

    captures(W_KNIGHT, SQ_D5, PAWN) << CaptureHistory::MAX;

    CHECK(captures(W_KNIGHT, SQ_D5, PAWN) > 0);
    CHECK(captures(W_KNIGHT, SQ_D5, KNIGHT) == 0);
    CHECK(captures(W_BISHOP, SQ_D5, PAWN) == 0);
    CHECK(captures(W_KNIGHT, SQ_E5, PAWN) == 0);

    captures.clear();
    CHECK(captures(W_KNIGHT, SQ_D5, PAWN) == 0);
}

TEST_CASE("the new history tables saturate like the old one") {
    ContinuationHistory continuation;
    CaptureHistory captures;

    for (int i = 0; i < 10000; ++i) {
        continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) << PieceToHistory::MAX;
        captures(W_KNIGHT, SQ_D5, PAWN) << CaptureHistory::MAX;
    }

    CHECK(continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) <= PieceToHistory::MAX);
    CHECK(captures(W_KNIGHT, SQ_D5, PAWN) <= CaptureHistory::MAX);

    for (int i = 0; i < 10000; ++i) {
        continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) << -PieceToHistory::MAX;
        captures(W_KNIGHT, SQ_D5, PAWN) << -CaptureHistory::MAX;
    }

    CHECK(continuation(W_KNIGHT, SQ_F3)(B_PAWN, SQ_E5) >= -PieceToHistory::MAX);
    CHECK(captures(W_KNIGHT, SQ_D5, PAWN) >= -CaptureHistory::MAX);
}

TEST_CASE("continuation history changes quiet move ordering") {
    Position pos("r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 0 8");

    ButterflyHistory history;
    CaptureHistory captures;
    ContinuationHistory continuation;

    std::vector<Move> quiets;
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        if (!pos.capture_stage(em.move)) quiets.push_back(em.move);

    REQUIRE(quiets.size() > 3);

    const Move favourite = quiets.back();
    PieceToHistory& row = continuation(B_KNIGHT, SQ_F6);
    row(pos.moved_piece(favourite), favourite.to_sq()) << PieceToHistory::MAX;

    ContinuationRows rows;
    rows.rows[0] = &row;

    MovePicker mp(pos, Move::none(), history, captures, rows, Killers{}, Move::none());

    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) {
        if (pos.capture_stage(m)) continue;

        CAPTURE(move_to_uci(m, true));
        CHECK(m == favourite);
        break;
    }
}
