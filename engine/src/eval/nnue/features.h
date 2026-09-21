// The input feature index. One of the two places the network's layout is
// defined -- the other is `train/format.py`, and `nnue_parity_test` is what
// fails when they disagree.
//
// A perspective sees its own pieces as "ours" and the board from its own
// side: Black's view is the board flipped vertically with the colours
// swapped, so a single weight matrix serves both sides and a white knight on
// f3 seen by White is the same feature as a black knight on f6 seen by Black.

#ifndef HORIZON_NNUE_FEATURES_H
#define HORIZON_NNUE_FEATURES_H

#include "horizon/nnue.h"
#include "horizon/types.h"

namespace horizon::nnue {

constexpr int feature(Color perspective, Piece pc, Square s) {
    const Square sq = perspective == WHITE ? s : flip_rank(s);
    return (color_of(pc) != perspective) * 384 + (type_of(pc) - 1) * 64 + sq;
}

static_assert(feature(WHITE, W_PAWN, SQ_A1) == 0);
static_assert(feature(WHITE, B_KING, SQ_H8) == FEATURES - 1);
static_assert(feature(WHITE, W_KNIGHT, SQ_F3) == feature(BLACK, B_KNIGHT, SQ_F6));
static_assert(feature(BLACK, W_PAWN, SQ_A1) == 384 + 56);

}  // namespace horizon::nnue

#endif  // HORIZON_NNUE_FEATURES_H
