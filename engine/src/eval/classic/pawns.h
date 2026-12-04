// Pawn structure, and the hash table that makes it affordable.
//
// Pawn structure is the most expensive part of a handcrafted evaluation and
// the most repetitive: a search explores thousands of positions that differ
// only in where the pieces stand, and the pawns are identical across all of
// them. Caching on the pawn key -- which the position already maintains
// incrementally -- turns a per-node cost into a per-structure one, and the
// hit rate in a real search is well over 95%.
//
// The entry also carries the passed pawns, because the terms that want them
// are not in this file. King safety wants to know which pawns are running,
// and the endgame terms want their distance to each king; recomputing that
// is exactly the work the table exists to avoid.

#ifndef HORIZON_EVAL_PAWNS_H
#define HORIZON_EVAL_PAWNS_H

#include <array>
#include <cstring>

#include "horizon/attacks.h"
#include "horizon/bitboard.h"
#include "horizon/params.h"
#include "horizon/position.h"
#include "horizon/score.h"
#include "horizon/weights.h"

#include "terms.h"

namespace horizon::pawns {

struct Entry {
    Key key = 0;
    Score score;  // from White's point of view
    Bitboard passed[COLOR_NB]{};
    Bitboard attacks[COLOR_NB]{};
    Bitboard span[COLOR_NB]{};  // every square in front of a pawn, both files adjacent
};

// Every square strictly in front of `s` from `c`'s point of view, on the
// file and both adjacent files -- the region an enemy pawn must occupy to
// stop this one being passed.
inline Bitboard passed_span(Color c, Square s) {
    const int r = int(rank_of(s));
    const Bitboard ahead = c == WHITE ? (r >= 7 ? 0ULL : ~0ULL << (8 * (r + 1)))
                                      : (r <= 0 ? 0ULL : (1ULL << (8 * r)) - 1);

    const Bitboard file = file_bb(s);
    return ahead & (file | shift<EAST>(file) | shift<WEST>(file));
}

inline Bitboard forward_file(Color c, Square s) {
    const int r = int(rank_of(s));
    const Bitboard ahead = c == WHITE ? (r >= 7 ? 0ULL : ~0ULL << (8 * (r + 1)))
                                      : (r <= 0 ? 0ULL : (1ULL << (8 * r)) - 1);
    return ahead & file_bb(s);
}

// One colour's pawn structure, from that colour's point of view.
inline Score evaluate_side(const Position& pos, Color us, Entry& entry) {
    const Color them = ~us;
    const Bitboard ours = pos.pieces(us, PAWN);
    const Bitboard theirs = pos.pieces(them, PAWN);
    const Bitboard ourAttacks = pawn_attacks_bb(us, ours);
    const Bitboard theirAttacks = pawn_attacks_bb(them, theirs);

    Score score;

    for (Bitboard b = ours; b;) {
        const Square s = pop_lsb(b);
        const Rank rank = relative_rank(us, s);
        const Bitboard file = file_bb(s);
        const Bitboard adjacent = shift<EAST>(file) | shift<WEST>(file);

        const bool doubled = forward_file(us, s) & ours;
        const bool isolated = !(adjacent & ours);
        const bool passed = !(passed_span(us, s) & theirs);

        // Supported: defended by one of ours. Phalanx: side by side with one.
        // Both mean the pawn cannot be attacked by a piece without that piece
        // being met by a pawn, which is what makes a chain hard to break.
        const bool supported = ourAttacks & s;
        const bool phalanx = adjacent & rank_bb(s) & ours;

        // Backward: no friendly pawn beside or behind it on an adjacent file
        // to help it advance, and the square in front is covered by an enemy
        // pawn. A pawn that simply cannot move forward without being taken,
        // and cannot be defended by another pawn if it is attacked.
        const Bitboard behindSpan = passed_span(them, s) & adjacent;
        const Square front = us == WHITE ? Square(s + 8) : Square(s - 8);
        const bool backward =
            !passed && !(behindSpan & ours) && (rank < RANK_7) && (theirAttacks & front);

        if (passed) {
            entry.passed[us] |= s;
            score += terms::PassedPawn[rank];
        }
        if (supported || phalanx) {
            score += terms::Connected[rank] * (phalanx ? 2 : 1);
        }
        if (isolated) {
            score += Score{-params::pawn_isolated_mg, -params::pawn_isolated_eg};
        }
        if (doubled) {
            score += Score{-params::pawn_doubled_mg, -params::pawn_doubled_eg};
        }
        if (backward) {
            score += Score{-params::pawn_backward_mg, -params::pawn_backward_eg};
        }
    }

    entry.attacks[us] = ourAttacks;

    Bitboard span = 0;
    for (Bitboard b = ours; b;) span |= passed_span(us, pop_lsb(b));
    entry.span[us] = span;

    return score;
}

// A direct-mapped table. No replacement policy and no ageing: a pawn
// structure that has been evicted is one line of work to recompute, and
// every scheme for deciding which to keep costs more than it saves at this
// hit rate.
class Table {
public:
    static constexpr std::size_t SIZE = 1 << 14;

    const Entry& probe(const Position& pos) {
        const Key key = pos.pawn_key();
        Entry& entry = entries_[key & (SIZE - 1)];

        // A cache keyed on the pawn structure is exactly wrong while the
        // weights are moving underneath it: the structure is unchanged and
        // the score it is worth is not. A tuner reading stale entries
        // measures an evaluation that no longer exists and converges,
        // confidently, on nothing.
        if constexpr (!weights::TUNING) {
            if (entry.key == key) return entry;
        }

        entry = Entry{};
        entry.key = key;
        entry.score = evaluate_side(pos, WHITE, entry) - evaluate_side(pos, BLACK, entry);
        return entry;
    }

    // Entry{} is all zeros, as the memset this replaces was; assigning it
    // keeps the compiler's type checks (-Wclass-memaccess: Score has
    // constructors, so memset on it is formally undefined).
    void clear() { entries_.fill(Entry{}); }

private:
    std::array<Entry, SIZE> entries_{};
};

}  // namespace horizon::pawns

#endif  // HORIZON_EVAL_PAWNS_H
