// Move-ordering statistics.
//
// Every table here answers the same question in a different way: "has this
// move been good before?" Ordering is the single largest factor in how much
// alpha-beta actually prunes, so these are worth more Elo than most of the
// pruning heuristics that get the credit.
//
// Values are updated with gravity: a bonus moves the entry toward its limit
// by an amount that shrinks as it approaches, so entries saturate instead of
// running away and a table that was right a thousand nodes ago can still
// change its mind.

#ifndef HORIZON_HISTORY_H
#define HORIZON_HISTORY_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>

#include "horizon/types.h"

namespace horizon {

// D is the saturation limit; the stored type must be able to hold it.
template <typename T, int D>
class StatsEntry {
public:
    void operator=(const T& v) { entry_ = v; }
    operator const T&() const { return entry_; }

    void operator<<(int bonus) {
        static_assert(D <= std::numeric_limits<T>::max(), "the limit must fit in the entry");

        bonus = std::clamp(bonus, -D, D);
        entry_ += T(bonus - entry_ * std::abs(bonus) / D);
    }

private:
    T entry_ = 0;
};

// Indexed by [colour][from_to]. "Butterfly" because the from-to pair ignores
// which piece moved, which is a deliberate loss of precision: it makes the
// table small enough to stay warm and general enough to fill up quickly.
class ButterflyHistory {
public:
    static constexpr int MAX = 7183;

    void clear() { std::memset(table_, 0, sizeof(table_)); }

    StatsEntry<std::int16_t, MAX>& operator()(Color c, Move m) {
        return table_[c][m.from_to()];
    }
    const StatsEntry<std::int16_t, MAX>& operator()(Color c, Move m) const {
        return table_[c][m.from_to()];
    }

private:
    StatsEntry<std::int16_t, MAX> table_[COLOR_NB][int(SQUARE_NB) * int(SQUARE_NB)] = {};
};

// How good a quiet move was, given what was played N plies ago. Indexed by
// [previous piece][previous to-square][this piece][this to-square].
//
// The butterfly table asks "is this move usually good?"; this asks "is this
// move usually good *here*", where "here" is defined by the recent sequence
// rather than by the position. That is a much sharper question, and it is
// most of what separates a well-ordered search from a merely ordered one.
class PieceToHistory {
public:
    static constexpr int MAX = 29952;

    void clear() { std::memset(table_, 0, sizeof(table_)); }

    StatsEntry<std::int16_t, MAX>& operator()(Piece pc, Square to) { return table_[pc][to]; }
    const StatsEntry<std::int16_t, MAX>& operator()(Piece pc, Square to) const {
        return table_[pc][to];
    }

private:
    StatsEntry<std::int16_t, MAX> table_[PIECE_NB][SQUARE_NB] = {};
};

// One PieceToHistory per (piece, square) the previous move landed on.
class ContinuationHistory {
public:
    void clear() {
        for (auto& row : table_)
            for (auto& entry : row) entry.clear();
    }

    PieceToHistory& operator()(Piece pc, Square to) { return table_[pc][to]; }
    const PieceToHistory& operator()(Piece pc, Square to) const { return table_[pc][to]; }

private:
    PieceToHistory table_[PIECE_NB][SQUARE_NB] = {};
};

// How good a capture was, keyed on what moved, where to, and what was taken.
// Captures are ordered by SEE and MVV-LVA, which say what the exchange is
// worth but nothing about whether it tends to work.
class CaptureHistory {
public:
    static constexpr int MAX = 10692;

    void clear() { std::memset(table_, 0, sizeof(table_)); }

    StatsEntry<std::int16_t, MAX>& operator()(Piece pc, Square to, PieceType captured) {
        return table_[pc][to][captured];
    }
    const StatsEntry<std::int16_t, MAX>& operator()(Piece pc, Square to,
                                                    PieceType captured) const {
        return table_[pc][to][captured];
    }

private:
    StatsEntry<std::int16_t, MAX> table_[PIECE_NB][SQUARE_NB][PIECE_TYPE_NB] = {};
};

// The refutation of the opponent's last move. One slot per (piece, square)
// they moved to: "when they play a knight to f6, this is what answers it."
class CounterMoveHistory {
public:
    void clear() { std::memset(table_, 0, sizeof(table_)); }

    Move& operator()(Piece pc, Square to) { return table_[pc][to]; }
    Move operator()(Piece pc, Square to) const { return table_[pc][to]; }

private:
    Move table_[PIECE_NB][SQUARE_NB] = {};
};

// Quiet moves that caused a cutoff at this ply, in a sibling node. Two slots,
// because the best refutation and the second-best are both worth trying
// before anything the history tables suggest.
struct Killers {
    Move first = Move::none();
    Move second = Move::none();

    void update(Move m) {
        if (m != first) {
            second = first;
            first = m;
        }
    }

    void clear() { first = second = Move::none(); }
    bool contains(Move m) const { return m == first || m == second; }
};

// The standard shape: grows with depth, capped so that one lucky cutoff at
// depth 30 cannot dominate everything the table learned below it.
constexpr int history_bonus(int depth) { return std::min(155 * depth - 90, 1500); }

}  // namespace horizon

#endif  // HORIZON_HISTORY_H
