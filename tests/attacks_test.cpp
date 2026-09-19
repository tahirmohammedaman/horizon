#include "horizon/attacks.h"

#include <doctest/doctest.h>

#include "horizon/bitboard.h"
#include "horizon/random.h"

using namespace horizon;

namespace {

// Independent reference slider, written deliberately unlike the production
// one: it walks file/rank coordinates directly instead of using the Direction
// enum, square arithmetic, or the shift<> templates. A shared bug in the
// square-stepping logic would otherwise cancel out and the test would pass
// while movegen was wrong.
Bitboard reference_slider(Square sq, Bitboard occupied, bool rook) {
    static const int rook_dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int bishop_dirs[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const auto& dirs = rook ? rook_dirs : bishop_dirs;

    Bitboard out = 0;
    const int f0 = int(file_of(sq));
    const int r0 = int(rank_of(sq));

    for (int i = 0; i < 4; ++i) {
        int f = f0 + dirs[i][0];
        int r = r0 + dirs[i][1];

        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            const Bitboard bit = 1ULL << (r * 8 + f);
            out |= bit;
            if (occupied & bit) break;  // blocker is attacked, nothing past it
            f += dirs[i][0];
            r += dirs[i][1];
        }
    }
    return out;
}

}  // namespace

TEST_CASE("knight attacks") {
    CHECK(popcount(attacks_bb<KNIGHT>(SQ_A1)) == 2);
    CHECK(popcount(attacks_bb<KNIGHT>(SQ_B1)) == 3);
    CHECK(popcount(attacks_bb<KNIGHT>(SQ_C1)) == 4);
    CHECK(popcount(attacks_bb<KNIGHT>(SQ_D4)) == 8);
    CHECK(popcount(attacks_bb<KNIGHT>(SQ_H8)) == 2);

    CHECK(attacks_bb<KNIGHT>(SQ_A1) == (SQ_B3 | SQ_C2));

    SUBCASE("no edge wrapping") {
        // A knight on H1 must not appear on the A file.
        CHECK((attacks_bb<KNIGHT>(SQ_H1) & FILE_A_BB) == 0);
        CHECK((attacks_bb<KNIGHT>(SQ_A1) & FILE_H_BB) == 0);
        CHECK((attacks_bb<KNIGHT>(SQ_G2) & FILE_A_BB) == 0);
    }

    SUBCASE("total over all squares") {
        int total = 0;
        for (Square s = SQ_A1; s <= SQ_H8; ++s) total += popcount(attacks_bb<KNIGHT>(s));
        CHECK(total == 336);
    }
}

TEST_CASE("king attacks") {
    CHECK(popcount(attacks_bb<KING>(SQ_A1)) == 3);
    CHECK(popcount(attacks_bb<KING>(SQ_E1)) == 5);
    CHECK(popcount(attacks_bb<KING>(SQ_D4)) == 8);

    CHECK((attacks_bb<KING>(SQ_H4) & FILE_A_BB) == 0);

    int total = 0;
    for (Square s = SQ_A1; s <= SQ_H8; ++s) total += popcount(attacks_bb<KING>(s));
    CHECK(total == 420);
}

TEST_CASE("pawn attacks") {
    CHECK(pawn_attacks_bb(WHITE, SQ_E4) == (SQ_D5 | SQ_F5));
    CHECK(pawn_attacks_bb(BLACK, SQ_E4) == (SQ_D3 | SQ_F3));

    CHECK(pawn_attacks_bb(WHITE, SQ_A2) == square_bb(SQ_B3));
    CHECK(pawn_attacks_bb(WHITE, SQ_H2) == square_bb(SQ_G3));

    SUBCASE("colour symmetry") {
        // Black's attacks are white's, mirrored across the middle of the board.
        for (Square s = SQ_A2; s <= SQ_H7; ++s) {
            Bitboard mirrored = 0;
            Bitboard w = pawn_attacks_bb(WHITE, s);
            while (w) mirrored |= flip_rank(pop_lsb(w));
            CHECK(pawn_attacks_bb(BLACK, flip_rank(s)) == mirrored);
        }
    }
}

TEST_CASE("sliding attacks on an empty board") {
    CHECK(popcount(attacks_bb<ROOK>(SQ_A1, 0)) == 14);
    CHECK(popcount(attacks_bb<ROOK>(SQ_D4, 0)) == 14);
    CHECK(popcount(attacks_bb<BISHOP>(SQ_A1, 0)) == 7);
    CHECK(popcount(attacks_bb<BISHOP>(SQ_D4, 0)) == 13);
    CHECK(popcount(attacks_bb<QUEEN>(SQ_D4, 0)) == 27);

    CHECK(attacks_bb<ROOK>(SQ_A1, 0) == ((FILE_A_BB | RANK_1_BB) ^ square_bb(SQ_A1)));
}

TEST_CASE("sliding attacks stop at blockers") {
    const Bitboard occ = SQ_A4 | SQ_D1;

    // Rook on a1 reaches a4 (capturable) but not a5.
    CHECK((attacks_bb<ROOK>(SQ_A1, occ) & SQ_A4) != 0);
    CHECK((attacks_bb<ROOK>(SQ_A1, occ) & SQ_A5) == 0);
    CHECK((attacks_bb<ROOK>(SQ_A1, occ) & SQ_D1) != 0);
    CHECK((attacks_bb<ROOK>(SQ_A1, occ) & SQ_E1) == 0);
}

// The test that actually validates the magic tables. A magic collision shows
// up as a wrong attack set for some specific occupancy, which perft would
// eventually catch as a mysterious illegal move -- far more cheaply caught
// here.
TEST_CASE("magic lookups match the reference for random occupancies") {
    PRNG rng(20260919ULL);

    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        for (int trial = 0; trial < 2000; ++trial) {
            // Mix densities: sparse boards exercise long rays, dense boards
            // exercise the high-index end of each square's table.
            Bitboard occ = rng.rand<Bitboard>();
            if (trial % 3 == 1) occ &= rng.rand<Bitboard>();
            if (trial % 3 == 2) occ &= rng.rand<Bitboard>() & rng.rand<Bitboard>();

            const Bitboard rook_ref = reference_slider(s, occ, true);
            const Bitboard bishop_ref = reference_slider(s, occ, false);

            REQUIRE(attacks_bb<ROOK>(s, occ) == rook_ref);
            REQUIRE(attacks_bb<BISHOP>(s, occ) == bishop_ref);
            REQUIRE(attacks_bb<QUEEN>(s, occ) == (rook_ref | bishop_ref));
        }
    }
}

TEST_CASE("magic lookups match the reference for exhaustive edge occupancies") {
    // Every subset of the relevant-occupancy mask for a handful of squares,
    // which covers each square's table completely rather than sampling it.
    for (Square s : {SQ_A1, SQ_D4, SQ_H8, SQ_E1, SQ_B7}) {
        for (bool rook : {true, false}) {
            const Magic& m = rook ? RookMagics[s] : BishopMagics[s];

            Bitboard b = 0;
            do {
                const Bitboard got = rook ? attacks_bb<ROOK>(s, b) : attacks_bb<BISHOP>(s, b);
                REQUIRE(got == reference_slider(s, b, rook));
                b = (b - m.mask) & m.mask;  // Carry-Rippler over all subsets
            } while (b);
        }
    }
}

TEST_CASE("between_bb") {
    // Interior squares plus the endpoint.
    CHECK(between_bb(SQ_A1, SQ_A4) == (SQ_A2 | SQ_A3 | square_bb(SQ_A4)));
    CHECK(between_bb(SQ_A1, SQ_C3) == (SQ_B2 | square_bb(SQ_C3)));

    // Adjacent squares have no interior, so just the endpoint.
    CHECK(between_bb(SQ_A1, SQ_A2) == square_bb(SQ_A2));

    // Unaligned squares degenerate to the endpoint alone, which is what makes
    // "capture the checker or block" one mask even for knight checks.
    CHECK(between_bb(SQ_A1, SQ_B3) == square_bb(SQ_B3));

    CHECK(between_bb(SQ_A1, SQ_H8) ==
          (SQ_B2 | SQ_C3 | SQ_D4 | SQ_E5 | SQ_F6 | SQ_G7 | square_bb(SQ_H8)));
}

TEST_CASE("line_bb") {
    CHECK(line_bb(SQ_A1, SQ_A4) == FILE_A_BB);
    CHECK(line_bb(SQ_A1, SQ_D1) == RANK_1_BB);

    // Extends past both squares to the board edge.
    CHECK((line_bb(SQ_C3, SQ_D4) & SQ_A1) != 0);
    CHECK((line_bb(SQ_C3, SQ_D4) & SQ_H8) != 0);

    // Unaligned squares share no line.
    CHECK(line_bb(SQ_B1, SQ_C3) == 0);

    CHECK(aligned(SQ_A1, SQ_D4, SQ_H8));
    CHECK(!aligned(SQ_A1, SQ_D4, SQ_H7));
}
