// Bitboard primitives: set operations, shifts, and the precomputed
// between/line tables that pin detection depends on.

#ifndef HORIZON_BITBOARD_H
#define HORIZON_BITBOARD_H

#include <bit>
#include <cassert>
#include <cstdlib>
#include <string>

#include "horizon/types.h"

namespace horizon {

namespace bitboards {
// Builds every precomputed table in this header and in attacks.h.
// Must run before anything else touches them.
void init();
}  // namespace bitboards

constexpr Bitboard EMPTY_BB = 0ULL;
constexpr Bitboard ALL_SQUARES = ~EMPTY_BB;
constexpr Bitboard DARK_SQUARES = 0xAA55AA55AA55AA55ULL;

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_B_BB = FILE_A_BB << 1;
constexpr Bitboard FILE_C_BB = FILE_A_BB << 2;
constexpr Bitboard FILE_D_BB = FILE_A_BB << 3;
constexpr Bitboard FILE_E_BB = FILE_A_BB << 4;
constexpr Bitboard FILE_F_BB = FILE_A_BB << 5;
constexpr Bitboard FILE_G_BB = FILE_A_BB << 6;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;

constexpr Bitboard RANK_1_BB = 0xFFULL;
constexpr Bitboard RANK_2_BB = RANK_1_BB << (8 * 1);
constexpr Bitboard RANK_3_BB = RANK_1_BB << (8 * 2);
constexpr Bitboard RANK_4_BB = RANK_1_BB << (8 * 3);
constexpr Bitboard RANK_5_BB = RANK_1_BB << (8 * 4);
constexpr Bitboard RANK_6_BB = RANK_1_BB << (8 * 5);
constexpr Bitboard RANK_7_BB = RANK_1_BB << (8 * 6);
constexpr Bitboard RANK_8_BB = RANK_1_BB << (8 * 7);

// Chebyshev distance, indexed [from][to].
extern std::uint8_t SquareDistance[SQUARE_NB][SQUARE_NB];

// BetweenBB[s1][s2]: the squares strictly between s1 and s2 when they share a
// ray, *plus* s2 itself. Including the endpoint is deliberate -- it makes the
// "capture the checker or block the check" mask a single lookup. Empty (except
// s2) when the squares do not share a ray.
extern Bitboard BetweenBB[SQUARE_NB][SQUARE_NB];

// LineBB[s1][s2]: the full rank, file or diagonal through both squares,
// extended to the board edges. Zero when they share no ray. Used to test
// whether a pinned piece is staying on its pin ray.
extern Bitboard LineBB[SQUARE_NB][SQUARE_NB];

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------
constexpr Bitboard square_bb(Square s) {
    assert(is_ok(s));
    return 1ULL << s;
}

constexpr Bitboard file_bb(File f) { return FILE_A_BB << f; }
constexpr Bitboard file_bb(Square s) { return file_bb(file_of(s)); }
constexpr Bitboard rank_bb(Rank r) { return RANK_1_BB << (8 * r); }
constexpr Bitboard rank_bb(Square s) { return rank_bb(rank_of(s)); }

// ---------------------------------------------------------------------------
// Square/bitboard mixing operators
// ---------------------------------------------------------------------------
constexpr Bitboard operator&(Bitboard b, Square s) { return b & square_bb(s); }
constexpr Bitboard operator|(Bitboard b, Square s) { return b | square_bb(s); }
constexpr Bitboard operator^(Bitboard b, Square s) { return b ^ square_bb(s); }
constexpr Bitboard& operator&=(Bitboard& b, Square s) { return b &= square_bb(s); }
constexpr Bitboard& operator|=(Bitboard& b, Square s) { return b |= square_bb(s); }
constexpr Bitboard& operator^=(Bitboard& b, Square s) { return b ^= square_bb(s); }
constexpr Bitboard operator|(Square a, Square b) { return square_bb(a) | square_bb(b); }

// The reversed operand order matters. Without these, `SQ_B2 | some_bitboard`
// does not fail to compile -- Square decays to int and the expression becomes
// a plain integer OR of the square *index* with the bitboard, silently
// producing garbage. These overloads make the natural spelling correct.
constexpr Bitboard operator&(Square s, Bitboard b) { return square_bb(s) & b; }
constexpr Bitboard operator|(Square s, Bitboard b) { return square_bb(s) | b; }
constexpr Bitboard operator^(Square s, Bitboard b) { return square_bb(s) ^ b; }

constexpr bool more_than_one(Bitboard b) { return b & (b - 1); }

// ---------------------------------------------------------------------------
// Shifts
//
// Files are masked before shifting so pieces cannot wrap around the board
// edge -- shifting H-file east must produce nothing, not A-file on the next
// rank.
// ---------------------------------------------------------------------------
template <Direction D>
constexpr Bitboard shift(Bitboard b) {
    if constexpr (D == NORTH)
        return b << 8;
    else if constexpr (D == SOUTH)
        return b >> 8;
    else if constexpr (D == NORTH + NORTH)
        return b << 16;
    else if constexpr (D == SOUTH + SOUTH)
        return b >> 16;
    else if constexpr (D == EAST)
        return (b & ~FILE_H_BB) << 1;
    else if constexpr (D == WEST)
        return (b & ~FILE_A_BB) >> 1;
    else if constexpr (D == NORTH_EAST)
        return (b & ~FILE_H_BB) << 9;
    else if constexpr (D == NORTH_WEST)
        return (b & ~FILE_A_BB) << 7;
    else if constexpr (D == SOUTH_EAST)
        return (b & ~FILE_H_BB) >> 7;
    else if constexpr (D == SOUTH_WEST)
        return (b & ~FILE_A_BB) >> 9;
    else
        return 0;
}

// All squares attacked by pawns of colour c standing on b.
template <Color C>
constexpr Bitboard pawn_attacks_bb(Bitboard b) {
    return C == WHITE ? shift<NORTH_WEST>(b) | shift<NORTH_EAST>(b)
                      : shift<SOUTH_WEST>(b) | shift<SOUTH_EAST>(b);
}

inline Bitboard pawn_attacks_bb(Color c, Bitboard b) {
    return c == WHITE ? pawn_attacks_bb<WHITE>(b) : pawn_attacks_bb<BLACK>(b);
}

// ---------------------------------------------------------------------------
// Bit scanning
// ---------------------------------------------------------------------------
inline int popcount(Bitboard b) { return std::popcount(b); }

inline Square lsb(Bitboard b) {
    assert(b);
    return Square(std::countr_zero(b));
}

inline Square msb(Bitboard b) {
    assert(b);
    return Square(63 ^ std::countl_zero(b));
}

// The least significant bit, still as a bitboard. Used where the square index
// is not wanted -- clearing one attacker out of an occupancy, for instance.
constexpr Bitboard least_significant_square_bb(Bitboard b) {
    assert(b);
    return b & -b;
}

inline Square pop_lsb(Bitboard& b) {
    assert(b);
    const Square s = lsb(b);
    b &= b - 1;
    return s;
}

// The rearmost square from c's point of view: least significant for white,
// most significant for black.
inline Square frontmost_sq(Color c, Bitboard b) { return c == WHITE ? msb(b) : lsb(b); }

// ---------------------------------------------------------------------------
// Distance
// ---------------------------------------------------------------------------
template <typename T = Square>
inline int distance(Square a, Square b);

template <>
inline int distance<File>(Square a, Square b) {
    return std::abs(file_of(a) - file_of(b));
}

template <>
inline int distance<Rank>(Square a, Square b) {
    return std::abs(rank_of(a) - rank_of(b));
}

template <>
inline int distance<Square>(Square a, Square b) {
    return SquareDistance[a][b];
}

// ---------------------------------------------------------------------------
// Ray relationships
// ---------------------------------------------------------------------------
inline Bitboard between_bb(Square s1, Square s2) { return BetweenBB[s1][s2]; }
inline Bitboard line_bb(Square s1, Square s2) { return LineBB[s1][s2]; }

// True when the three squares lie on one rank, file or diagonal.
inline bool aligned(Square s1, Square s2, Square s3) { return line_bb(s1, s2) & s3; }

// ---------------------------------------------------------------------------
// Debugging
// ---------------------------------------------------------------------------
std::string pretty(Bitboard b);

}  // namespace horizon

#endif  // HORIZON_BITBOARD_H
