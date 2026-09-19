#include "horizon/eval.h"
#include "horizon/params.h"

namespace horizon {

Value ClassicEval::evaluate(const Position& pos) const {
    const Color us = pos.side_to_move();

    // Non-pawn material is already maintained incrementally by do_move, so
    // only the pawns need counting.
    const Value material = pos.non_pawn_material(us) - pos.non_pawn_material(~us) +
                           PawnValue * (pos.count<PAWN>(us) - pos.count<PAWN>(~us));

    return material + params::tempo;
}

}  // namespace horizon
