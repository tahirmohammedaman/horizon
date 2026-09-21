// Move generation.
//
// Four generation types partition or cover the move set:
//
//   CAPTURES      captures and all promotions (the qsearch "noisy" set)
//   QUIETS        everything else, including castling
//   NON_EVASIONS  CAPTURES + QUIETS, for when the side to move is not in check
//   EVASIONS      only moves that could possibly answer a check
//   LEGAL         the filtered truth; what perft and the root counts
//
// CAPTURES and QUIETS are disjoint and together equal NON_EVASIONS. A quiet
// promotion counts as noisy because a new queen is the least quiet thing on a
// chessboard, and because qsearch needs it.
//
// Everything except LEGAL is pseudo-legal: moves that leave the king in check
// are still in the list. Search filters them with Position::legal(), which is
// a handful of instructions, rather than paying for a make/unmake here.

#ifndef HORIZON_MOVEGEN_H
#define HORIZON_MOVEGEN_H

#include <cstddef>

#include "horizon/position.h"
#include "horizon/types.h"

namespace horizon {

// QUIET_CHECKS is the subset of QUIETS that gives check. Like QUIETS it is
// only valid when the side to move is not in check.
enum GenType { CAPTURES, QUIETS, QUIET_CHECKS, EVASIONS, NON_EVASIONS, LEGAL };

// 218 is the highest legal move count found for any reachable position.
constexpr std::size_t MAX_MOVES = 256;

// A move with a slot for its ordering score. Converts to Move implicitly so
// callers that do not care about ordering never have to mention it.
struct ExtMove {
    Move move;
    int value = 0;

    ExtMove() = default;
    constexpr ExtMove(Move m) : move(m) {}

    constexpr operator Move() const { return move; }

    // Generators write bare Moves into the list; the score is assigned later
    // by move ordering, so resetting it here is the intended behaviour.
    ExtMove& operator=(Move m) {
        move = m;
        value = 0;
        return *this;
    }

    friend bool operator<(const ExtMove& a, const ExtMove& b) { return a.value < b.value; }
};

template <GenType T>
ExtMove* generate(const Position& pos, ExtMove* moveList);

// LEGAL is a full specialisation rather than an instantiation: it runs one of
// the others and then filters. Declared here so that a MoveList<LEGAL> in
// another translation unit cannot quietly instantiate the primary template.
template <>
ExtMove* generate<LEGAL>(const Position& pos, ExtMove* moveList);

extern template ExtMove* generate<CAPTURES>(const Position&, ExtMove*);
extern template ExtMove* generate<QUIETS>(const Position&, ExtMove*);
extern template ExtMove* generate<EVASIONS>(const Position&, ExtMove*);
extern template ExtMove* generate<NON_EVASIONS>(const Position&, ExtMove*);

// Range-for wrapper that owns its buffer.
template <GenType T>
struct MoveList {
    explicit MoveList(const Position& pos) : last_(generate<T>(pos, moves_)) {}

    const ExtMove* begin() const { return moves_; }
    const ExtMove* end() const { return last_; }
    std::size_t size() const { return std::size_t(last_ - moves_); }
    bool contains(Move m) const {
        for (const ExtMove& em : *this)
            if (em.move == m) return true;
        return false;
    }

private:
    ExtMove moves_[MAX_MOVES];
    ExtMove* last_;
};

}  // namespace horizon

#endif  // HORIZON_MOVEGEN_H
