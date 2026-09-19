// Static exchange evaluation.
//
// SEE decides which captures quiescence bothers with and how the main search
// orders them, so a sign error here shows up as "the engine hangs pieces"
// rather than as a crash. Every case is one whose swap-off can be worked out
// by hand, and each is asserted at three thresholds -- below the true value,
// at it, and one centipawn above -- so a case cannot pass by accident.

#include <doctest/doctest.h>

#include <string>

#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/position.h"

using namespace horizon;

namespace {

// `value` is the exact material swing the exchange should produce. Asserting
// the boundary in both directions pins it down completely.
void check_see(const char* fen, const char* move, Value value, const char* note) {
    CAPTURE(std::string(fen));
    CAPTURE(std::string(move));
    CAPTURE(std::string(note));
    CAPTURE(value);

    Position pos(fen);
    const Move m = uci_to_move(pos, move);
    REQUIRE(m != Move::none());

    CHECK(pos.see_ge(m, value));
    CHECK(pos.see_ge(m, value - 1));
    CHECK_FALSE(pos.see_ge(m, value + 1));
}

}  // namespace

TEST_CASE("SEE - undefended captures win the piece outright") {
    check_see("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1", "e4d5", PawnValue,
              "nothing defends d5, so exd5 simply wins a pawn");

    check_see("2r3k1/8/8/8/8/8/8/2R1K3 w - - 0 1", "c1c8", RookValue,
              "Rxc8 wins a rook; the black king on g8 is nowhere near it");
}

TEST_CASE("SEE - an even trade is worth nothing, and that still clears zero") {
    check_see("4k3/8/2p5/3p4/4P3/8/8/4K3 w - - 0 1", "e4d5", VALUE_ZERO,
              "exd5 cxd5: pawn for pawn");

    check_see("2r1r1k1/8/8/8/8/8/8/2R1R1K1 w - - 0 1", "c1c8", VALUE_ZERO,
              "Rxc8 Rxc8: rook for rook, and white's second rook cannot reach c8");
}

TEST_CASE("SEE - losing captures") {
    check_see("4k3/3p4/8/8/8/8/8/3RK3 w - - 0 1", "d1d7", PawnValue - RookValue,
              "Rxd7 Kxd7: a rook for a pawn");

    check_see("6k1/3p4/8/8/8/8/8/3RK3 w - - 0 1", "d1d7", PawnValue,
              "the same position with the black king on g8, where d7 is undefended");
}

TEST_CASE("SEE - x-rays join the exchange as the pieces in front of them leave") {
    // White rooks are doubled on the d-file: d1's attack on d5 only exists
    // once d2 has captured and vacated the square.
    //
    //   Rxd5 (+100)  Nxd5 (-500)  Rxd5 (+320)  =  -80
    //
    // Missing the x-ray would stop the sequence at Nxd5 and report 0, so the
    // -80 boundary is exactly what distinguishes the two.
    check_see("4k3/8/1n6/3p4/8/8/3R4/3RK3 w - - 0 1", "d2d5",
              PawnValue - RookValue + KnightValue, "doubled rooks behind one another");
}

TEST_CASE("SEE - a pinned defender does not defend") {
    // Ba4 pins Bc6 to the black king on e8 along a4-b5-c6-d7-e8. The bishop
    // nominally covers d5 but cannot legally recapture there, so the pawn is
    // free. Ignoring the pin would make this look like losing a rook for a
    // pawn instead.
    check_see("4k3/8/2b5/3p4/B7/8/8/3RK3 w - - 0 1", "d1d5", PawnValue,
              "the only defender of d5 is pinned");
}

TEST_CASE("SEE - a king cannot recapture into an attacked square") {
    // Bg2 covers d5 through the empty e4, so after Rxd5 the black king on c6
    // is the only attacker left and is not allowed to take.
    check_see("8/8/2k5/3p4/8/8/6B1/3RK3 w - - 0 1", "d1d5", PawnValue,
              "the king is the last defender, and the square is still covered");
}

TEST_CASE("SEE - special move types are treated as break-even") {
    // Promotions, en passant and castling change material in ways the
    // exchange loop does not model. All three are rare, and pretending they
    // are exactly level is both safe and cheap.
    Position promo("4k3/1P6/8/8/8/8/8/4K3 w - - 0 1");
    const Move promotion = uci_to_move(promo, "b7b8q");
    REQUIRE(promotion.type_of() == PROMOTION);
    CHECK(promo.see_ge(promotion, VALUE_ZERO));
    CHECK_FALSE(promo.see_ge(promotion, 1));

    Position ep("8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1");
    const Move enPassant = uci_to_move(ep, "c4d3");
    REQUIRE(enPassant.type_of() == EN_PASSANT);
    CHECK(ep.see_ge(enPassant, VALUE_ZERO));
    CHECK_FALSE(ep.see_ge(enPassant, 1));

    Position castle("4k3/8/8/8/8/8/8/4K2R w K - 0 1");
    const Move castling = uci_to_move(castle, "e1g1");
    REQUIRE(castling.type_of() == CASTLING);
    CHECK(castle.see_ge(castling, VALUE_ZERO));
    CHECK_FALSE(castle.see_ge(castling, 1));
}

TEST_CASE("SEE - a quiet move is break-even") {
    check_see("4k3/8/8/8/8/8/8/3RK3 w - - 0 1", "d1d5", VALUE_ZERO,
              "nothing is captured and nothing recaptures");
}

TEST_CASE("SEE - bounds hold across every capture in real positions") {
    // Property test: no capture can lose more than the moving piece, and none
    // can win more than the piece it takes. Cheap, and it catches sign errors
    // in positions far messier than anything worth hand-checking.
    const char* const fens[] = {
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r2q1rk1/1b2bppp/p2p1n2/1p2p3/4P3/1BN2N1P/PPP2PP1/R1BQR1K1 w - - 0 12",
    };

    for (const char* fen : fens) {
        Position pos(fen);

        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            if (em.move.type_of() != NORMAL || !pos.capture(em.move)) continue;

            const Value victim = PieceValue[pos.piece_on(em.move.to_sq())];
            const Value attacker = PieceValue[pos.moved_piece(em.move)];

            CAPTURE(std::string(fen));
            CAPTURE(move_to_uci(em.move));

            CHECK(pos.see_ge(em.move, victim - attacker));
            CHECK_FALSE(pos.see_ge(em.move, victim + 1));
        }
    }
}
