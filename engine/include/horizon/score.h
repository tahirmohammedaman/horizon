// A score that knows the difference between the middlegame and the endgame.
//
// Almost every evaluation term is worth a different amount at different points
// in the game. A king on g1 behind three pawns is excellent while queens are
// on and nearly worthless once they come off; a passed pawn is the reverse.
// Carrying one number for each and interpolating between them at the end is
// the standard answer, and it is the single structural decision that separates
// an evaluation that can be tuned from one that cannot.
//
// The two halves are kept as separate ints rather than packed into one 32-bit
// word. Packing is the traditional trick and saves an add per term, but the
// endgame half then has to be extracted with a sign-correcting shift that is
// easy to get subtly wrong, and the compiler keeps both halves in registers
// either way. Measured: no difference in bench nodes per second.

#ifndef HORIZON_SCORE_H
#define HORIZON_SCORE_H

#include "horizon/types.h"

namespace horizon {

struct Score {
    Value mg = 0;
    Value eg = 0;

    constexpr Score() = default;
    constexpr Score(Value midgame, Value endgame) : mg(midgame), eg(endgame) {}

    // clang-format off
    constexpr Score& operator+=(Score o) { mg += o.mg; eg += o.eg; return *this; }
    constexpr Score& operator-=(Score o) { mg -= o.mg; eg -= o.eg; return *this; }

    constexpr friend Score operator+(Score a, Score b) { return {a.mg + b.mg, a.eg + b.eg}; }
    constexpr friend Score operator-(Score a, Score b) { return {a.mg - b.mg, a.eg - b.eg}; }
    constexpr friend Score operator-(Score a) { return {-a.mg, -a.eg}; }
    constexpr friend Score operator*(Score a, int n) { return {a.mg * n, a.eg * n}; }
    constexpr friend Score operator*(int n, Score a) { return a * n; }

    constexpr friend bool operator==(Score a, Score b) { return a.mg == b.mg && a.eg == b.eg; }
    // clang-format on
};

// The phase of the game, from 24 (everything on the board) down to 0 (bare
// kings). Weighted by how much each piece contributes to the position being
// a middlegame: queens dominate, because their presence is what makes king
// safety matter and what keeps passed pawns from running.
//
// Counted from pieces rather than from material so that a promotion or an
// unusual material balance cannot push it out of range.
constexpr int PHASE_MIDGAME = 24;

constexpr int PhaseWeight[PIECE_TYPE_NB] = {
    0,  // no piece
    0,  // pawn    -- pawns do not decide whether it is an endgame
    1,  // knight
    1,  // bishop
    2,  // rook
    4,  // queen
    0,  // king
};

// Blend the two halves. `phase` is clamped by the caller's count, but clamp
// here too: a position with three queens a side is legal, and an evaluation
// that returns nonsense for it would be a real bug reached by a real search.
constexpr Value interpolate(Score score, int phase) {
    phase = phase > PHASE_MIDGAME ? PHASE_MIDGAME : (phase < 0 ? 0 : phase);
    return (score.mg * phase + score.eg * (PHASE_MIDGAME - phase)) / PHASE_MIDGAME;
}

}  // namespace horizon

#endif  // HORIZON_SCORE_H
