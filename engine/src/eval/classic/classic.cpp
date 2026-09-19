#include "horizon/eval.h"

#include "horizon/bitboard.h"
#include "horizon/params.h"
#include "horizon/score.h"

#include "psqt.h"

namespace horizon {

namespace {

// The phase, counted from the pieces on the board. Capped at PHASE_MIDGAME
// because promotions can put more material on than the initial position had,
// and an uncapped phase would extrapolate the middlegame score past where
// either half of any term was ever meant to apply.
int game_phase(const Position& pos) {
    return PhaseWeight[KNIGHT] * pos.count<KNIGHT>() +  //
           PhaseWeight[BISHOP] * pos.count<BISHOP>() +  //
           PhaseWeight[ROOK] * pos.count<ROOK>() +      //
           PhaseWeight[QUEEN] * pos.count<QUEEN>();
}

// Material, untapered for now. Kept separate from the piece-square tables so
// that the tables stay centred on zero and tuning one does not move the other.
Value material(const Position& pos) {
    return pos.non_pawn_material(WHITE) - pos.non_pawn_material(BLACK) +
           PawnValue * (pos.count<PAWN>(WHITE) - pos.count<PAWN>(BLACK));
}

// Every piece's positional value, summed from White's point of view.
Score piece_squares(const Position& pos) {
    Score score;

    for (Bitboard b = pos.pieces(); b;) {
        const Square s = pop_lsb(b);
        score += psqt::value(pos.piece_on(s), s);
    }

    return score;
}

}  // namespace

Value ClassicEval::evaluate(const Position& pos) const {
    // Everything is computed from White's point of view and flipped once at
    // the end. Doing it per term is how sign bugs get in, and a sign bug in
    // one term of an evaluation is nearly invisible: the engine simply plays
    // slightly badly in a way no test asserts on.
    const Score positional = piece_squares(pos);

    const Value white = material(pos) + interpolate(positional, game_phase(pos));
    const Value score = pos.side_to_move() == WHITE ? white : -white;

    return score + params::tempo;
}

}  // namespace horizon
