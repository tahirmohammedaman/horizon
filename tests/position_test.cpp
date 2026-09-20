// Position: FEN, incremental hashing, make/unmake symmetry, notation, draws.
//
// The recurring shape here is "the incrementally maintained value must equal
// the one computed from scratch". Zobrist keys, pawn keys and non-pawn
// material are all updated by hand inside do_move, and every one of them is a
// silent-corruption risk: nothing crashes when a key drifts, the engine just
// starts reading other positions' search results out of the transposition
// table and playing worse for no visible reason.

#include "horizon/position.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/random.h"

using namespace horizon;

namespace {

const char* const FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",
    "4k3/8/8/8/8/8/8/4K2R w K - 0 1",
    // Castling that checks along the back rank, through the vacated king
    // square. See the dedicated cases below for why this is here.
    "7p/8/8/8/8/8/8/1k2K2R w K - 0 1",
    "p7/8/8/8/8/8/8/R3K1k1 w Q - 0 1",
};

// Everything do_move maintains incrementally, recomputed the slow way.
struct Snapshot {
    std::string fen;
    Key key;
    Key pawnKey;
    Value npm[COLOR_NB];

    explicit Snapshot(const Position& pos)
        : fen(pos.fen()),
          key(pos.key()),
          pawnKey(pos.pawn_key()),
          npm{pos.non_pawn_material(WHITE), pos.non_pawn_material(BLACK)} {}

    bool operator==(const Snapshot&) const = default;
};

void check_incremental(const Position& pos) {
    // Re-parsing the emitted FEN rebuilds every derived field from scratch, so
    // any drift in the incremental path shows up as a mismatch here.
    const Position fresh(pos.fen());

    CAPTURE(pos.fen());
    CHECK(pos.key() == fresh.key());
    CHECK(pos.pawn_key() == fresh.pawn_key());
    CHECK(pos.non_pawn_material(WHITE) == fresh.non_pawn_material(WHITE));
    CHECK(pos.non_pawn_material(BLACK) == fresh.non_pawn_material(BLACK));
    CHECK(pos.checkers() == fresh.checkers());
    CHECK(pos.blockers_for_king(WHITE) == fresh.blockers_for_king(WHITE));
    CHECK(pos.blockers_for_king(BLACK) == fresh.blockers_for_king(BLACK));
}

}  // namespace

TEST_CASE("FEN round-trips") {
    for (const char* fen : FENS) {
        CAPTURE(std::string(fen));
        CHECK(Position(fen).fen() == std::string(fen));
    }
}

TEST_CASE("FEN rejects malformed input") {
    CHECK_THROWS_AS(Position("not a fen"), std::invalid_argument);
    CHECK_THROWS_AS(Position("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP w KQkq - 0 1"),
                    std::invalid_argument);
    CHECK_THROWS_AS(Position("8/8/8/8/8/8/8/8 w - - 0 1"), std::invalid_argument);
    CHECK_THROWS_AS(Position("4k3/8/8/8/8/8/8/4K3 w KQ - 0 1"), std::invalid_argument);

    // The side not to move is in check, which no legal game can produce.
    CHECK_THROWS_AS(Position("4k3/8/8/8/8/8/4r3/4K3 b - - 0 1"), std::invalid_argument);

    // The move counters are optional.
    CHECK_NOTHROW(Position("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -"));
}

TEST_CASE("an en passant square nobody can use is not recorded") {
    // Black's pawn just double-pushed, but no white pawn is in range. Keeping
    // the square would give this position a different key from the identical
    // one reached by two single pushes.
    const Position pos("4k3/8/8/3p4/8/8/8/4K3 w - d6 0 1");
    CHECK(pos.ep_square() == SQ_NONE);

    // Here one is, so it is.
    const Position capturable("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    CHECK(capturable.ep_square() == SQ_D6);
}

TEST_CASE("double push only sets the en passant square when a capture exists") {
    Position pos("4k3/8/8/8/8/8/3P4/4K3 w - - 0 1");
    pos.do_move(uci_to_move(pos, "d2d4"));
    CHECK(pos.ep_square() == SQ_NONE);

    Position withPawn("4k3/8/8/8/2p5/8/3P4/4K3 w - - 0 1");
    withPawn.do_move(uci_to_move(withPawn, "d2d4"));
    CHECK(withPawn.ep_square() == SQ_D3);
}

TEST_CASE("make and unmake restore the position exactly") {
    PRNG rng(20260919ULL);

    for (const char* fen : FENS) {
        Position pos(fen);

        for (int game = 0; game < 50; ++game) {
            Position p(fen);
            std::vector<Move> played;

            for (int ply = 0; ply < 24; ++ply) {
                const MoveList<LEGAL> moves(p);
                if (moves.size() == 0) break;

                // Every move from this node must leave the position untouched
                // once it is taken back, not just the one we follow.
                const Snapshot before(p);
                for (const ExtMove& em : moves) {
                    p.do_move(em.move);
                    p.undo_move(em.move);
                    CAPTURE(p.fen());
                    CAPTURE(move_to_uci(em.move, true));
                    REQUIRE(Snapshot(p) == before);
                }

                const Move m = moves.begin()[rng.rand<std::uint64_t>() % moves.size()].move;
                p.do_move(m);
                played.push_back(m);

                check_incremental(p);
            }

            // Unwinding the whole game must land back on the root.
            const Snapshot root{Position(fen)};
            while (!played.empty()) {
                p.undo_move(played.back());
                played.pop_back();
            }
            CHECK(Snapshot(p) == root);
        }
    }
}

TEST_CASE("null moves are reversible and flip only the side to move") {
    for (const char* fen : FENS) {
        Position pos(fen);
        if (pos.checkers()) continue;

        const Snapshot before(pos);
        const Color stm = pos.side_to_move();

        pos.do_null_move();
        CHECK(pos.side_to_move() == ~stm);
        CHECK(pos.key() != before.key);
        CHECK(pos.ep_square() == SQ_NONE);

        pos.undo_null_move();
        CHECK(Snapshot(pos) == before);
    }
}

TEST_CASE("castling rights are lost by the right moves") {
    SUBCASE("king move loses both") {
        Position pos("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
        pos.do_move(uci_to_move(pos, "e1e2"));
        CHECK(!pos.can_castle(WHITE_CASTLING));
        CHECK(pos.can_castle(BLACK_CASTLING));
    }

    SUBCASE("rook move loses its own side") {
        Position pos("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
        pos.do_move(uci_to_move(pos, "h1h2"));
        CHECK(!pos.can_castle(WHITE_OO));
        CHECK(pos.can_castle(WHITE_OOO));
    }

    SUBCASE("capturing a rook loses the opponent's right") {
        Position pos("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
        pos.do_move(uci_to_move(pos, "a1a8"));
        CHECK(!pos.can_castle(BLACK_OOO));
        CHECK(pos.can_castle(BLACK_OO));
        CHECK(!pos.can_castle(WHITE_OOO));
    }

    SUBCASE("castling moves both pieces and is reversible") {
        Position pos("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
        const Snapshot before(pos);

        const Move m = uci_to_move(pos, "e1g1");
        REQUIRE(m != Move::none());
        CHECK(m.type_of() == CASTLING);
        CHECK(m.to_sq() == SQ_H1);  // encoded king-takes-own-rook

        pos.do_move(m);
        CHECK(pos.piece_on(SQ_G1) == W_KING);
        CHECK(pos.piece_on(SQ_F1) == W_ROOK);
        CHECK(pos.empty(SQ_E1));
        CHECK(pos.empty(SQ_H1));
        check_incremental(pos);

        pos.undo_move(m);
        CHECK(Snapshot(pos) == before);
    }
}

TEST_CASE("castling gives check through the square the king vacated") {
    // White castles: the king leaves e1 and the rook lands on f1, checking
    // the black king on b1 along the back rank -- through e1, which the same
    // move emptied.
    //
    // The checkSquares table is built before the move, while the king is
    // still on e1 blocking that ray, so it cannot see this. Getting it wrong
    // does not produce a wrong score: do_move believes the caller's
    // givesCheck flag, so the opponent is told it is not in check, generates
    // ordinary moves instead of evasions, and leaves its king to be captured.
    //
    // Every published perft position has the enemy king on the far rank,
    // where a castling rook can only check down a file -- which checkSquares
    // computes correctly. That is why perft did not catch this.
    Position pos("7p/8/8/8/8/8/8/1k2K2R w K - 0 1");

    const Move castle = uci_to_move(pos, "e1g1");
    REQUIRE(castle != Move::none());
    REQUIRE(castle.type_of() == CASTLING);

    CHECK(pos.gives_check(castle));

    pos.do_move(castle);
    CHECK(pos.checkers() != 0);
    CHECK(pos.piece_on(SQ_F1) == W_ROOK);
    CHECK(pos.piece_on(SQ_G1) == W_KING);

    // Black has a pawn as well as the king, so the consequence is visible:
    // told it was not in check, it would happily push the pawn and leave the
    // king to be taken. Every generated move must answer the check.
    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        Position after(pos);
        after.do_move(em.move);
        CAPTURE(move_to_uci(em.move));
        CHECK(after.pos_is_ok());
    }
    CHECK(MoveList<LEGAL>(pos).size() == 3);  // Ka2, Kb2, Kc2; the pawn cannot help
}

TEST_CASE("queenside castling gives check the same way") {
    // The mirror image: the rook lands on d1 and checks along the back rank,
    // through e1.
    Position pos("p7/8/8/8/8/8/8/R3K1k1 w Q - 0 1");

    const Move castle = uci_to_move(pos, "e1c1");
    REQUIRE(castle.type_of() == CASTLING);

    CHECK(pos.gives_check(castle));

    pos.do_move(castle);
    CHECK(pos.checkers() != 0);
}

TEST_CASE("gives_check agrees with actually making the move") {
    PRNG rng(777ULL);

    for (const char* fen : FENS) {
        for (int game = 0; game < 40; ++game) {
            Position p(fen);

            for (int ply = 0; ply < 20; ++ply) {
                const MoveList<LEGAL> moves(p);
                if (moves.size() == 0) break;

                for (const ExtMove& em : moves) {
                    const bool predicted = p.gives_check(em.move);
                    p.do_move(em.move, predicted);
                    const bool actual = bool(p.checkers());
                    p.undo_move(em.move);

                    CAPTURE(p.fen());
                    CAPTURE(move_to_uci(em.move, true));
                    REQUIRE(predicted == actual);
                }

                p.do_move(moves.begin()[rng.rand<std::uint64_t>() % moves.size()].move);
            }
        }
    }
}

TEST_CASE("repetition and the fifty-move rule") {
    Position pos("4k3/8/8/8/8/8/8/R3K3 w - - 0 1");

    // Shuffle the rook back and forth; the position repeats on the fourth ply.
    for (const char* mv : {"a1a2", "e8e7", "a2a1", "e7e8"}) pos.do_move(uci_to_move(pos, mv));
    CHECK(pos.is_draw(8));
    CHECK(pos.has_repeated());

    // A pawn move is irreversible, so nothing before it can repeat.
    Position fresh("4k3/8/8/8/8/8/P7/R3K3 w - - 0 1");
    fresh.do_move(uci_to_move(fresh, "a2a4"));
    CHECK(!fresh.has_repeated());
    CHECK(fresh.rule50_count() == 0);

    // The halfmove clock is read from the FEN and counted from there.
    const Position nearly("4k3/8/8/8/8/8/8/R3K3 w - - 99 60");
    CHECK(nearly.rule50_count() == 99);
    CHECK(Position("4k3/8/8/8/8/8/8/R3K3 w - - 100 60").is_draw(1));
}

TEST_CASE("insufficient material") {
    CHECK(Position("4k3/8/8/8/8/8/8/4K3 w - - 0 1").is_insufficient_material());
    CHECK(Position("4k3/8/8/8/8/8/8/3NK3 w - - 0 1").is_insufficient_material());
    CHECK(Position("4k3/8/8/8/8/8/8/3BK3 w - - 0 1").is_insufficient_material());

    // Bishops on the same colour cannot mate; on opposite colours they can.
    CHECK(Position("2b1k3/8/8/8/8/8/8/3BK3 w - - 0 1").is_insufficient_material());
    CHECK(!Position("3bk3/8/8/8/8/8/8/3BK3 w - - 0 1").is_insufficient_material());

    CHECK(!Position("4k3/8/8/8/8/8/P7/4K3 w - - 0 1").is_insufficient_material());
    CHECK(!Position("4k3/8/8/8/8/8/8/2BNK3 w - - 0 1").is_insufficient_material());
}

TEST_CASE("SAN") {
    SUBCASE("basic moves") {
        Position pos(START_FEN);
        CHECK(move_to_san(pos, uci_to_move(pos, "e2e4")) == "e4");
        CHECK(move_to_san(pos, uci_to_move(pos, "g1f3")) == "Nf3");
    }

    SUBCASE("captures and checks") {
        Position pos("rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2");
        CHECK(move_to_san(pos, uci_to_move(pos, "e4d5")) == "exd5");

        Position check("4k3/8/8/8/8/8/8/R3K3 w Q - 0 1");
        CHECK(move_to_san(check, uci_to_move(check, "a1a8")) == "Ra8+");
    }

    SUBCASE("disambiguation") {
        // Two knights reach d2: differ by file.
        Position files("4k3/8/8/8/8/8/8/1N2KN2 w - - 0 1");
        CHECK(move_to_san(files, uci_to_move(files, "b1d2")) == "Nbd2");

        // Two rooks reach a3 on the same file: differ by rank.
        Position ranks("4k3/8/8/8/R7/8/8/R3K3 w - - 0 1");
        CHECK(move_to_san(ranks, uci_to_move(ranks, "a1a3")) == "R1a3");

        // Two queens reach e4 from different files, and the move is check.
        Position withCheck("4k3/8/8/8/8/8/8/1Q2K2Q w - - 0 1");
        CHECK(move_to_san(withCheck, uci_to_move(withCheck, "b1e4")) == "Qbe4+");

        // Queens on a1, a5 and e1 all reach e5. For the one on a1 neither the
        // file nor the rank is unique, so the whole square is needed.
        Position both("2k5/8/8/Q7/8/8/8/Q3Q2K w - - 0 1");
        CHECK(move_to_san(both, uci_to_move(both, "a1e5")) == "Qa1e5");
        CHECK(move_to_san(both, uci_to_move(both, "a5e5")) == "Q5e5");
        CHECK(move_to_san(both, uci_to_move(both, "e1e5")) == "Qee5");
    }

    SUBCASE("castling, promotion and mate") {
        Position castle("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1");
        CHECK(move_to_san(castle, uci_to_move(castle, "e1g1")) == "O-O");
        CHECK(move_to_san(castle, uci_to_move(castle, "e1c1")) == "O-O-O");

        Position promote("4k3/1P6/8/8/8/8/8/4K3 w - - 0 1");
        CHECK(move_to_san(promote, uci_to_move(promote, "b7b8q")) == "b8=Q+");
        CHECK(move_to_san(promote, uci_to_move(promote, "b7b8n")) == "b8=N");

        Position mate("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1");
        CHECK(move_to_san(mate, uci_to_move(mate, "a1a8")) == "Ra8#");
    }
}

TEST_CASE("SAN names every legal move exactly once") {
    // Disambiguation is the whole difficulty in SAN, and getting it wrong
    // produces two moves with the same name rather than an obviously broken
    // string. A move list that says "Nd2" twice is unreplayable, and the web
    // frontend and any PGN we write both depend on it never happening.
    //
    // Hand-written cases cover the shapes that were thought of; this covers
    // the ones that were not, by walking real games and asserting the
    // property at every position along the way.
    PRNG rng(31415ULL);

    for (const char* fen : FENS) {
        for (int game = 0; game < 20; ++game) {
            Position pos(fen);

            for (int ply = 0; ply < 60; ++ply) {
                const MoveList<LEGAL> legal(pos);
                if (legal.size() == 0) break;

                std::vector<std::string> names;
                for (const ExtMove& em : legal) names.push_back(move_to_san(pos, em.move));

                std::sort(names.begin(), names.end());
                const auto duplicate = std::adjacent_find(names.begin(), names.end());

                if (duplicate != names.end()) {
                    CAPTURE(pos.fen());
                    CAPTURE(*duplicate);
                    FAIL("two legal moves share a SAN spelling");
                }

                pos.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
            }
        }
    }
}

TEST_CASE("UCI move strings round-trip") {
    for (const char* fen : FENS) {
        Position pos(fen);
        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            const std::string uci = move_to_uci(em.move);
            CAPTURE(uci);
            CHECK(uci_to_move(pos, uci) == em.move);
        }
    }

    // Castling is accepted in both spellings and rejected when illegal.
    Position pos("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    CHECK(uci_to_move(pos, "e1g1") == uci_to_move(pos, "e1h1"));
    CHECK(uci_to_move(pos, "e1e5") == Move::none());
    CHECK(uci_to_move(pos, "garbage") == Move::none());
}

TEST_CASE("a rejected FEN leaves the position untouched") {
    Position pos("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    const Snapshot before(pos);

    // Half of this parses before the error is found, so an in-place parse
    // would leave the board in pieces -- literally.
    CHECK_THROWS_AS(pos.set("rnbqkbnr/pppppppp/8/8 w KQkq - 0 1"), std::invalid_argument);
    CHECK(Snapshot(pos) == before);
    CHECK(pos.pos_is_ok());

    // And the position is still usable afterwards.
    CHECK(MoveList<LEGAL>(pos).size() == 48);  // Kiwipete
}

TEST_CASE("repetition: twofold is not a draw, threefold is") {
    // The search treats a single repetition as a draw, because a line that
    // can be repeated once can usually be repeated again and searching it
    // twice is wasted. The *rules* need three occurrences, and adjudicating a
    // game on two would end it a move early.
    Position pos("4k3/8/8/8/8/8/8/R3K3 w - - 0 1");

    const char* const shuffle[] = {"a1a2", "e8e7", "a2a1", "e7e8"};

    // First cycle: the starting position occurs for the second time.
    for (const char* mv : shuffle) pos.do_move(uci_to_move(pos, mv));
    CHECK(pos.has_repeated());
    CHECK_FALSE(pos.is_threefold_repetition());
    CHECK(pos.is_draw(8));        // inside the tree, one repetition is enough
    CHECK_FALSE(pos.is_draw(0));  // at the root it is not

    // Second cycle: now it has occurred three times.
    for (const char* mv : shuffle) pos.do_move(uci_to_move(pos, mv));
    CHECK(pos.is_threefold_repetition());
    CHECK(pos.is_draw(0));
}
