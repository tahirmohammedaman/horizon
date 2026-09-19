#include "horizon/zobrist.h"

#include <doctest/doctest.h>

#include <set>

using namespace horizon;

TEST_CASE("zobrist keys are all distinct") {
    std::set<Key> keys;

    for (Color c : {WHITE, BLACK})
        for (PieceType pt = PAWN; pt <= KING; ++pt)
            for (Square s = SQ_A1; s <= SQ_H8; ++s)
                keys.insert(zobrist::psq[make_piece(c, pt)][s]);

    CHECK(keys.size() == 768);  // 2 colours * 6 types * 64 squares

    for (File f = FILE_A; f <= FILE_H; ++f) keys.insert(zobrist::enpassant[f]);
    keys.insert(zobrist::side);
    keys.insert(zobrist::no_pawns);

    CHECK(keys.size() == 768 + 8 + 2);
}

TEST_CASE("no key is zero") {
    for (Color c : {WHITE, BLACK})
        for (PieceType pt = PAWN; pt <= KING; ++pt)
            for (Square s = SQ_A1; s <= SQ_H8; ++s)
                REQUIRE(zobrist::psq[make_piece(c, pt)][s] != 0);

    CHECK(zobrist::side != 0);
    CHECK(zobrist::no_pawns != 0);
    for (File f = FILE_A; f <= FILE_H; ++f) CHECK(zobrist::enpassant[f] != 0);
}

TEST_CASE("castling keys compose by xor") {
    // Removing one right from a combination must equal the key for the
    // remaining rights -- this is what make_move relies on when a rook moves.
    CHECK(zobrist::castling[NO_CASTLING] == 0);

    CHECK((zobrist::castling[WHITE_CASTLING] ^ zobrist::castling[WHITE_OO]) ==
          zobrist::castling[WHITE_OOO]);

    CHECK((zobrist::castling[ANY_CASTLING] ^ zobrist::castling[WHITE_CASTLING]) ==
          zobrist::castling[BLACK_CASTLING]);

    for (int a = 0; a < CASTLING_RIGHT_NB; ++a)
        for (int b = 0; b < CASTLING_RIGHT_NB; ++b)
            if ((a & b) == 0)  // disjoint rights
                REQUIRE((zobrist::castling[a] ^ zobrist::castling[b]) ==
                        zobrist::castling[a | b]);
}

TEST_CASE("key generation is deterministic across runs") {
    // Regenerating must not change anything: the transposition table, opening
    // books and stored test positions all depend on these exact values.
    const Key first_psq = zobrist::psq[W_PAWN][SQ_A1];
    const Key first_side = zobrist::side;

    zobrist::init();

    CHECK(zobrist::psq[W_PAWN][SQ_A1] == first_psq);
    CHECK(zobrist::side == first_side);
}
