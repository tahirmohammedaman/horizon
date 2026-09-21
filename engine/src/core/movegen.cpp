#include "horizon/movegen.h"

#include <cassert>

#include "horizon/attacks.h"
#include "horizon/bitboard.h"

namespace horizon {

namespace {

// All four promotion pieces, always. Restricting qsearch to queens (and
// knights) is a move-ordering decision, not a generation one -- keeping it out
// of here means perft and the search see the same move set.
template <GenType Type>
ExtMove* make_promotions(ExtMove* moveList, Square from, Square to) {
    if constexpr (Type != QUIETS)
        for (PieceType pt : {QUEEN, ROOK, BISHOP, KNIGHT})
            *moveList++ = Move::make<PROMOTION>(from, to, pt);

    return moveList;
}

template <Color Us, GenType Type>
ExtMove* generate_pawn_moves(const Position& pos, ExtMove* moveList, Bitboard target) {
    constexpr Color Them = ~Us;
    constexpr Bitboard TRank7BB = (Us == WHITE ? RANK_7_BB : RANK_2_BB);
    constexpr Bitboard TRank3BB = (Us == WHITE ? RANK_3_BB : RANK_6_BB);
    constexpr Direction Up = pawn_push(Us);
    constexpr Direction UpRight = (Us == WHITE ? NORTH_EAST : SOUTH_WEST);
    constexpr Direction UpLeft = (Us == WHITE ? NORTH_WEST : SOUTH_EAST);

    const Bitboard emptySquares = ~pos.pieces();
    // While in check only the checker is worth capturing; anything else leaves
    // the king attacked and would be thrown away by legal() anyway.
    const Bitboard enemies = Type == EVASIONS ? pos.checkers() : pos.pieces(Them);

    const Bitboard pawnsOn7 = pos.pieces(Us, PAWN) & TRank7BB;
    const Bitboard pawnsNotOn7 = pos.pieces(Us, PAWN) & ~TRank7BB;

    // Single and double pushes, promotions excluded.
    if constexpr (Type != CAPTURES) {
        Bitboard b1 = shift<Up>(pawnsNotOn7) & emptySquares;
        Bitboard b2 = shift<Up>(b1 & TRank3BB) & emptySquares;

        if constexpr (Type == EVASIONS) {
            // Only pushes that block the check.
            b1 &= target;
            b2 &= target;
        }

        while (b1) {
            const Square to = pop_lsb(b1);
            *moveList++ = Move(to - Up, to);
        }
        while (b2) {
            const Square to = pop_lsb(b2);
            *moveList++ = Move(to - Up - Up, to);
        }
    }

    // Promotions, by capture or by push.
    if constexpr (Type != QUIETS) {
        if (pawnsOn7) {
            Bitboard b1 = shift<UpRight>(pawnsOn7) & enemies;
            Bitboard b2 = shift<UpLeft>(pawnsOn7) & enemies;
            Bitboard b3 = shift<Up>(pawnsOn7) & emptySquares;

            if constexpr (Type == EVASIONS) b3 &= target;

            while (b1) {
                const Square to = pop_lsb(b1);
                moveList = make_promotions<Type>(moveList, to - UpRight, to);
            }
            while (b2) {
                const Square to = pop_lsb(b2);
                moveList = make_promotions<Type>(moveList, to - UpLeft, to);
            }
            while (b3) {
                const Square to = pop_lsb(b3);
                moveList = make_promotions<Type>(moveList, to - Up, to);
            }
        }

        // Ordinary captures.
        Bitboard b1 = shift<UpRight>(pawnsNotOn7) & enemies;
        Bitboard b2 = shift<UpLeft>(pawnsNotOn7) & enemies;

        while (b1) {
            const Square to = pop_lsb(b1);
            *moveList++ = Move(to - UpRight, to);
        }
        while (b2) {
            const Square to = pop_lsb(b2);
            *moveList++ = Move(to - UpLeft, to);
        }

        if (pos.ep_square() != SQ_NONE) {
            const Square epSq = pos.ep_square();
            assert(rank_of(epSq) == relative_rank(Us, RANK_6));

            // Out of check, an en-passant capture only helps if it takes the
            // checking pawn or blocks the check. `enemies` above already
            // excluded the ep square, so this is decided here.
            const bool resolvesCheck =
                (pos.checkers() & (epSq - Up)) || (target & square_bb(epSq));

            if (Type != EVASIONS || resolvesCheck) {
                Bitboard b = pawnsNotOn7 & pawn_attacks_bb(Them, epSq);
                while (b) *moveList++ = Move::make<EN_PASSANT>(pop_lsb(b), epSq);
            }
        }
    }

    return moveList;
}

template <Color Us, PieceType Pt>
ExtMove* generate_moves(const Position& pos, ExtMove* moveList, Bitboard target) {
    static_assert(Pt != KING && Pt != PAWN, "king and pawn moves are generated separately");

    Bitboard bb = pos.pieces(Us, Pt);
    while (bb) {
        const Square from = pop_lsb(bb);
        Bitboard b = attacks_bb<Pt>(from, pos.pieces()) & target;
        while (b) *moveList++ = Move(from, pop_lsb(b));
    }

    return moveList;
}

template <Color Us, GenType Type>
ExtMove* generate_all(const Position& pos, ExtMove* moveList) {
    const Square ksq = pos.square<KING>(Us);

    // In double check nothing but a king move can help, so skip the rest.
    if (Type != EVASIONS || !more_than_one(pos.checkers())) {
        const Bitboard target = Type == EVASIONS       ? between_bb(ksq, lsb(pos.checkers()))
                                : Type == NON_EVASIONS ? ~pos.pieces(Us)
                                : Type == CAPTURES     ? pos.pieces(~Us)
                                                       : ~pos.pieces();

        moveList = generate_pawn_moves<Us, Type>(pos, moveList, target);
        moveList = generate_moves<Us, KNIGHT>(pos, moveList, target);
        moveList = generate_moves<Us, BISHOP>(pos, moveList, target);
        moveList = generate_moves<Us, ROOK>(pos, moveList, target);
        moveList = generate_moves<Us, QUEEN>(pos, moveList, target);
    }

    // The king can go anywhere not occupied by a friend; legal() decides which
    // of those squares are actually safe.
    Bitboard b = attacks_bb<KING>(ksq) & (Type == EVASIONS   ? ~pos.pieces(Us)
                                          : Type == CAPTURES ? pos.pieces(~Us)
                                          : Type == QUIETS   ? ~pos.pieces()
                                                             : ~pos.pieces(Us));
    while (b) *moveList++ = Move(ksq, pop_lsb(b));

    if constexpr (Type == QUIETS || Type == NON_EVASIONS) {
        for (CastlingRights cr : {Us & KING_SIDE, Us & QUEEN_SIDE})
            if (pos.can_castle(cr) && !pos.castling_impeded(cr))
                *moveList++ = Move::make<CASTLING>(ksq, pos.castling_rook_square(cr));
    }

    return moveList;
}

}  // namespace

template <GenType Type>
ExtMove* generate(const Position& pos, ExtMove* moveList) {
    static_assert(Type != LEGAL, "generate<LEGAL> has its own specialisation");
    assert((Type == EVASIONS) == bool(pos.checkers()));

    return pos.side_to_move() == WHITE ? generate_all<WHITE, Type>(pos, moveList)
                                       : generate_all<BLACK, Type>(pos, moveList);
}

template ExtMove* generate<CAPTURES>(const Position&, ExtMove*);
template ExtMove* generate<QUIETS>(const Position&, ExtMove*);
template ExtMove* generate<EVASIONS>(const Position&, ExtMove*);
template ExtMove* generate<NON_EVASIONS>(const Position&, ExtMove*);

// Only three kinds of pseudo-legal move can turn out to be illegal: a pinned
// piece leaving its ray, a king stepping into attack, and en passant. Testing
// only those keeps the filter off the critical path for the other 95%.
// Quiet moves filtered by gives_check(), rather than a generator of its own.
//
// A dedicated generator -- direct checks from the check squares, discovered
// checks from the blockers of the enemy king -- is faster and is also a
// second implementation of "does this move give check", which is exactly
// the question bug 5 in PROGRESS was about. gives_check() is O(1), tested
// against making the move, and already trusted by the search on every node.
// Quiet checks are generated at one quiescence ply per line, so the saving
// would be small and the risk would not.
template <>
ExtMove* generate<QUIET_CHECKS>(const Position& pos, ExtMove* moveList) {
    assert(!pos.checkers());

    ExtMove* const end = generate<QUIETS>(pos, moveList);
    ExtMove* out = moveList;
    for (ExtMove* p = moveList; p != end; ++p)
        if (pos.gives_check(p->move)) *out++ = *p;
    return out;
}

template <>
ExtMove* generate<LEGAL>(const Position& pos, ExtMove* moveList) {
    const Color us = pos.side_to_move();
    const Bitboard pinned = pos.blockers_for_king(us) & pos.pieces(us);
    const Square ksq = pos.square<KING>(us);

    ExtMove* cur = moveList;
    moveList = pos.checkers() ? generate<EVASIONS>(pos, moveList)
                              : generate<NON_EVASIONS>(pos, moveList);

    while (cur != moveList) {
        const Move m = cur->move;
        if (((pinned & m.from_sq()) || m.from_sq() == ksq || m.type_of() == EN_PASSANT) &&
            !pos.legal(m))
            *cur = *(--moveList);
        else
            ++cur;
    }

    return moveList;
}

}  // namespace horizon
