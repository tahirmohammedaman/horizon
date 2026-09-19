// Attack generation.
//
// Non-sliding pieces are a plain table lookup. Sliding pieces use magic
// bitboards: the relevant occupancy bits for a square are masked out,
// multiplied by a magic constant that maps them collision-free into a dense
// index, and used to look up a precomputed attack set.
//
// On CPUs with fast BMI2 the multiply-and-shift is replaced by a single
// _pext_u64, which extracts the masked bits directly. Same tables, same
// results -- see cmake/CompilerFlags.cmake for why that is a build-time
// choice rather than a runtime one.

#ifndef HORIZON_ATTACKS_H
#define HORIZON_ATTACKS_H

#include "horizon/bitboard.h"
#include "horizon/types.h"

#ifdef HORIZON_PEXT
#include <immintrin.h>
#endif

namespace horizon {

struct Magic {
    Bitboard mask;
    Bitboard magic;
    Bitboard* attacks;
    unsigned shift;

    unsigned index(Bitboard occupied) const {
#ifdef HORIZON_PEXT
        return unsigned(_pext_u64(occupied, mask));
#else
        return unsigned(((occupied & mask) * magic) >> shift);
#endif
    }

    Bitboard attacks_for(Bitboard occupied) const { return attacks[index(occupied)]; }
};

extern Magic RookMagics[SQUARE_NB];
extern Magic BishopMagics[SQUARE_NB];

extern Bitboard PawnAttacks[COLOR_NB][SQUARE_NB];

// Attacks on an otherwise empty board. Indexed by piece type; the PAWN slot is
// unused because pawn attacks are colour-dependent.
extern Bitboard PseudoAttacks[PIECE_TYPE_NB][SQUARE_NB];

namespace attacks {
void init();
}

// Attacks for a given occupancy. The knight and king ignore `occupied`; they
// accept it so that generic code templated on piece type does not need to
// special-case them.
template <PieceType Pt>
inline Bitboard attacks_bb(Square s, Bitboard occupied) {
    static_assert(Pt != PAWN, "pawn attacks are colour-dependent; use pawn_attacks_bb");
    assert(is_ok(s));

    if constexpr (Pt == BISHOP)
        return BishopMagics[s].attacks_for(occupied);
    else if constexpr (Pt == ROOK)
        return RookMagics[s].attacks_for(occupied);
    else if constexpr (Pt == QUEEN)
        return BishopMagics[s].attacks_for(occupied) | RookMagics[s].attacks_for(occupied);
    else
        return PseudoAttacks[Pt][s];
}

// Attacks on an empty board, for the non-sliding pieces.
template <PieceType Pt>
inline Bitboard attacks_bb(Square s) {
    static_assert(Pt != PAWN, "pawn attacks are colour-dependent; use pawn_attacks_bb");
    assert(is_ok(s));
    return PseudoAttacks[Pt][s];
}

// Runtime-dispatched form, for code that holds a PieceType in a variable.
inline Bitboard attacks_bb(PieceType pt, Square s, Bitboard occupied) {
    assert(is_ok(s));
    assert(pt != PAWN);

    switch (pt) {
        case BISHOP:
            return attacks_bb<BISHOP>(s, occupied);
        case ROOK:
            return attacks_bb<ROOK>(s, occupied);
        case QUEEN:
            return attacks_bb<QUEEN>(s, occupied);
        default:
            return PseudoAttacks[pt][s];
    }
}

inline Bitboard pawn_attacks_bb(Color c, Square s) {
    assert(is_ok(s));
    return PawnAttacks[c][s];
}

}  // namespace horizon

#endif  // HORIZON_ATTACKS_H
