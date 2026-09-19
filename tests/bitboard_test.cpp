#include "horizon/bitboard.h"

#include <doctest/doctest.h>

using namespace horizon;

TEST_CASE("square, file and rank construction") {
    CHECK(make_square(FILE_A, RANK_1) == SQ_A1);
    CHECK(make_square(FILE_H, RANK_8) == SQ_H8);
    CHECK(make_square(FILE_E, RANK_4) == SQ_E4);

    CHECK(file_of(SQ_E4) == FILE_E);
    CHECK(rank_of(SQ_E4) == RANK_4);

    CHECK(square_bb(SQ_A1) == 1ULL);
    CHECK(square_bb(SQ_H8) == (1ULL << 63));

    CHECK(file_bb(SQ_E4) == FILE_E_BB);
    CHECK(rank_bb(SQ_E4) == RANK_4_BB);
}

TEST_CASE("square mirroring") {
    CHECK(flip_rank(SQ_A1) == SQ_A8);
    CHECK(flip_rank(SQ_E4) == SQ_E5);
    CHECK(flip_file(SQ_A1) == SQ_H1);
    CHECK(flip_file(SQ_C3) == SQ_F3);

    CHECK(relative_square(WHITE, SQ_A1) == SQ_A1);
    CHECK(relative_square(BLACK, SQ_A1) == SQ_A8);

    CHECK(relative_rank(WHITE, SQ_A2) == RANK_2);
    CHECK(relative_rank(BLACK, SQ_A7) == RANK_2);
}

TEST_CASE("piece encoding") {
    CHECK(make_piece(WHITE, KNIGHT) == W_KNIGHT);
    CHECK(make_piece(BLACK, KNIGHT) == B_KNIGHT);

    CHECK(type_of(W_QUEEN) == QUEEN);
    CHECK(type_of(B_QUEEN) == QUEEN);
    CHECK(color_of(W_QUEEN) == WHITE);
    CHECK(color_of(B_QUEEN) == BLACK);

    CHECK(~WHITE == BLACK);
    CHECK(~BLACK == WHITE);

    // Round-trips for every real piece.
    for (Color c : {WHITE, BLACK})
        for (PieceType pt = PAWN; pt <= KING; ++pt) {
            const Piece pc = make_piece(c, pt);
            CHECK(type_of(pc) == pt);
            CHECK(color_of(pc) == c);
            CHECK(pc < PIECE_NB);
        }
}

TEST_CASE("bit scanning") {
    CHECK(popcount(0ULL) == 0);
    CHECK(popcount(ALL_SQUARES) == 64);
    CHECK(popcount(RANK_1_BB) == 8);
    CHECK(popcount(DARK_SQUARES) == 32);

    CHECK(lsb(square_bb(SQ_A1)) == SQ_A1);
    CHECK(lsb(SQ_C3 | SQ_H8) == SQ_C3);
    CHECK(msb(SQ_C3 | SQ_H8) == SQ_H8);

    SUBCASE("pop_lsb drains in ascending order") {
        Bitboard b = SQ_A1 | SQ_D4 | SQ_H8;
        CHECK(pop_lsb(b) == SQ_A1);
        CHECK(pop_lsb(b) == SQ_D4);
        CHECK(pop_lsb(b) == SQ_H8);
        CHECK(b == 0);
    }

    CHECK(!more_than_one(square_bb(SQ_E4)));
    CHECK(more_than_one(SQ_E4 | SQ_D5));
    CHECK(!more_than_one(0ULL));

    CHECK(frontmost_sq(WHITE, SQ_A2 | SQ_A7) == SQ_A7);
    CHECK(frontmost_sq(BLACK, SQ_A2 | SQ_A7) == SQ_A2);
}

TEST_CASE("shifts do not wrap around board edges") {
    CHECK(shift<NORTH>(square_bb(SQ_E4)) == square_bb(SQ_E5));
    CHECK(shift<SOUTH>(square_bb(SQ_E4)) == square_bb(SQ_E3));
    CHECK(shift<EAST>(square_bb(SQ_E4)) == square_bb(SQ_F4));
    CHECK(shift<WEST>(square_bb(SQ_E4)) == square_bb(SQ_D4));

    SUBCASE("off-board shifts produce nothing") {
        CHECK(shift<NORTH>(RANK_8_BB) == 0);
        CHECK(shift<SOUTH>(RANK_1_BB) == 0);
        CHECK(shift<EAST>(FILE_H_BB) == 0);
        CHECK(shift<WEST>(FILE_A_BB) == 0);
    }

    SUBCASE("no file wrapping") {
        // The classic bug: shifting east off the H file reappearing on the A
        // file one rank up.
        CHECK(shift<EAST>(square_bb(SQ_H4)) == 0);
        CHECK(shift<WEST>(square_bb(SQ_A4)) == 0);
        CHECK(shift<NORTH_EAST>(square_bb(SQ_H4)) == 0);
        CHECK(shift<NORTH_WEST>(square_bb(SQ_A4)) == 0);
        CHECK(shift<SOUTH_EAST>(square_bb(SQ_H4)) == 0);
        CHECK(shift<SOUTH_WEST>(square_bb(SQ_A4)) == 0);
    }

    CHECK(shift<NORTH_EAST>(square_bb(SQ_E4)) == square_bb(SQ_F5));
    CHECK(shift<NORTH_WEST>(square_bb(SQ_E4)) == square_bb(SQ_D5));
    CHECK(shift<SOUTH_EAST>(square_bb(SQ_E4)) == square_bb(SQ_F3));
    CHECK(shift<SOUTH_WEST>(square_bb(SQ_E4)) == square_bb(SQ_D3));

    CHECK(shift<NORTH>(shift<NORTH>(RANK_2_BB)) == RANK_4_BB);
}

TEST_CASE("set-wise pawn attacks") {
    CHECK(pawn_attacks_bb<WHITE>(RANK_2_BB) == RANK_3_BB);
    CHECK(pawn_attacks_bb<BLACK>(RANK_7_BB) == RANK_6_BB);

    CHECK(pawn_attacks_bb<WHITE>(square_bb(SQ_A2)) == square_bb(SQ_B3));
    CHECK(pawn_attacks_bb<WHITE>(square_bb(SQ_H2)) == square_bb(SQ_G3));
    CHECK(pawn_attacks_bb<WHITE>(RANK_8_BB) == 0);
}

TEST_CASE("distance") {
    CHECK(distance<Square>(SQ_A1, SQ_A1) == 0);
    CHECK(distance<Square>(SQ_A1, SQ_A2) == 1);
    CHECK(distance<Square>(SQ_A1, SQ_B2) == 1);  // Chebyshev, so diagonals are 1
    CHECK(distance<Square>(SQ_A1, SQ_H8) == 7);
    CHECK(distance<Square>(SQ_A1, SQ_H1) == 7);

    CHECK(distance<File>(SQ_A1, SQ_H8) == 7);
    CHECK(distance<Rank>(SQ_A1, SQ_H8) == 7);
    CHECK(distance<File>(SQ_A1, SQ_A8) == 0);
    CHECK(distance<Rank>(SQ_A1, SQ_H1) == 0);

    SUBCASE("symmetric") {
        for (Square a = SQ_A1; a <= SQ_H8; ++a)
            for (Square b = SQ_A1; b <= SQ_H8; ++b)
                REQUIRE(distance<Square>(a, b) == distance<Square>(b, a));
    }
}

TEST_CASE("move encoding") {
    SUBCASE("normal move") {
        const Move m(SQ_E2, SQ_E4);
        CHECK(m.from_sq() == SQ_E2);
        CHECK(m.to_sq() == SQ_E4);
        CHECK(m.type_of() == NORMAL);
        CHECK(m.is_ok());
    }

    SUBCASE("promotion carries its piece type") {
        for (PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN}) {
            const Move m = Move::make<PROMOTION>(SQ_E7, SQ_E8, pt);
            CHECK(m.from_sq() == SQ_E7);
            CHECK(m.to_sq() == SQ_E8);
            CHECK(m.type_of() == PROMOTION);
            CHECK(m.promotion_type() == pt);
        }
    }

    SUBCASE("en passant and castling") {
        const Move ep = Move::make<EN_PASSANT>(SQ_D5, SQ_E6);
        CHECK(ep.type_of() == EN_PASSANT);
        CHECK(ep.to_sq() == SQ_E6);

        // Castling is king-takes-own-rook, so e1h1 rather than e1g1.
        const Move oo = Move::make<CASTLING>(SQ_E1, SQ_H1);
        CHECK(oo.type_of() == CASTLING);
        CHECK(oo.from_sq() == SQ_E1);
        CHECK(oo.to_sq() == SQ_H1);
    }

    SUBCASE("none and null are distinguishable from real moves") {
        CHECK(!Move::none().is_ok());
        CHECK(!Move::null().is_ok());
        CHECK(Move::none() != Move::null());
        CHECK(!bool(Move::none()));
        CHECK(bool(Move::null()));
        CHECK(Move(SQ_E2, SQ_E4).is_ok());
    }

    SUBCASE("every from/to pair round-trips") {
        for (Square from = SQ_A1; from <= SQ_H8; ++from)
            for (Square to = SQ_A1; to <= SQ_H8; ++to) {
                const Move m(from, to);
                REQUIRE(m.from_sq() == from);
                REQUIRE(m.to_sq() == to);
            }
    }
}

TEST_CASE("castling rights arithmetic") {
    CastlingRights cr = ANY_CASTLING;
    CHECK((cr & WHITE_OO) != 0);

    cr &= ~WHITE_OO;
    CHECK((cr & WHITE_OO) == 0);
    CHECK((cr & WHITE_OOO) != 0);
    CHECK((cr & BLACK_CASTLING) == BLACK_CASTLING);

    CHECK(castling_rights(WHITE) == WHITE_CASTLING);
    CHECK(castling_rights(BLACK) == BLACK_CASTLING);
}

TEST_CASE("square and bitboard mix in either operand order") {
    // Square on the left must not decay to int and OR the square *index* into
    // the bitboard. Regression guard: this silently produced garbage before
    // the reversed-operand overloads existed.
    CHECK((SQ_B2 | square_bb(SQ_C3)) == (square_bb(SQ_B2) | square_bb(SQ_C3)));
    CHECK((square_bb(SQ_C3) | SQ_B2) == (square_bb(SQ_B2) | square_bb(SQ_C3)));

    CHECK((SQ_A1 & ALL_SQUARES) == square_bb(SQ_A1));
    CHECK((SQ_A1 & RANK_8_BB) == 0);
    CHECK((SQ_A1 ^ square_bb(SQ_A1)) == 0);

    CHECK(popcount(SQ_B2 | square_bb(SQ_C3)) == 2);
}

TEST_CASE("pretty prints a board-shaped diagram") {
    const std::string s = pretty(square_bb(SQ_A1));
    CHECK(s.find('X') != std::string::npos);
    CHECK(s.find("a   b   c") != std::string::npos);
    CHECK(popcount(square_bb(SQ_A1)) == 1);
}
