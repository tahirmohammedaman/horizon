// The two kernels the network spends its time in, one implementation per
// instruction set, chosen at runtime.
//
// **Every path must produce the same bits as the scalar one**, not merely
// close ones. Both kernels are integer arithmetic with the vector
// instructions' wrap-around semantics reproduced in the scalar code, so
// there is no rounding for the paths to disagree about -- any difference at
// all is a bug, and `nnue_parity_test` asserts equality rather than a
// tolerance for exactly that reason. The tolerance belongs to the
// float-versus-integer comparison, which is a different question.

#ifndef HORIZON_NNUE_SIMD_H
#define HORIZON_NNUE_SIMD_H

#include <cstdint>

#include "horizon/nnue.h"

namespace horizon::nnue {

// At most this many columns in one update: a castling move with a capture is
// impossible, so a move adds at most two and removes at most two, but a full
// refresh adds up to 32 at a time.
constexpr int MAX_COLUMNS = 32;

struct Kernels {
    // out[i] = in[i] + sum of adds[k][i] - sum of subs[k][i], wrapping in
    // int16. `out` may alias `in`.
    void (*update)(std::int16_t* out, const std::int16_t* in, const std::int16_t* const* adds,
                   int nAdd, const std::int16_t* const* subs, int nSub);

    // sum over i of clamp(acc[i], 0, QA)^2 * w[i], with the product
    // clamp * w taken in int16 first and the sum wrapping in int32 -- which
    // is what `madd_epi16` computes, and what the load-time weight check
    // guarantees cannot actually overflow.
    std::int32_t (*screlu_dot)(const std::int16_t* acc, const std::int16_t* w);
};

const Kernels& kernels();

// Shared by the from-scratch and the incremental evaluation, so the two
// differ only in how the accumulators were reached.
void refresh(const Network& net, const Position& pos, Color perspective, std::int16_t* acc);
Value output(const Network& net, const std::int16_t* us, const std::int16_t* them);

}  // namespace horizon::nnue

#endif  // HORIZON_NNUE_SIMD_H
