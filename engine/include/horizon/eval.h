// Evaluation, as a template policy rather than a virtual interface.
//
// NNUE evaluation is not a pure leaf function: it maintains an accumulator
// that has to be updated as the search makes and unmakes moves, so the real
// interface includes make/unmake hooks. With `virtual`, HorizonClassic would
// pay an indirect call on every node for hook bodies that do nothing. As a
// template parameter those compile to no instructions at all, and the search
// is instantiated exactly twice with the choice made once at the UCI boundary.
//
// M3 ships the material-only evaluation. HorizonClassic's real terms arrive in
// M7 and the network in M11; both plug in here without the search changing.

#ifndef HORIZON_EVAL_H
#define HORIZON_EVAL_H

#include <concepts>

#include "horizon/position.h"
#include "horizon/types.h"

namespace horizon {

// clang-format off
template <typename E>
concept EvalPolicy = requires(E e, const Position& pos, Move m) {
    { e.on_make_move(pos, m) } -> std::same_as<void>;
    { e.on_unmake_move() }     -> std::same_as<void>;
    { e.on_null_move() }       -> std::same_as<void>;
    { e.on_unmake_null() }     -> std::same_as<void>;
    { e.reset(pos) }           -> std::same_as<void>;
    { e.evaluate(pos) }        -> std::same_as<Value>;
};
// clang-format on

// Material and tempo, from the side to move's point of view.
//
// This is deliberately the whole evaluation for now. It is also the baseline
// the handcrafted terms in M7 are measured against, so leaving it honest
// matters more than making the engine look good this early.
class ClassicEval {
public:
    // All four hooks are empty by design; see the note above.
    void on_make_move(const Position&, Move) {}
    void on_unmake_move() {}
    void on_null_move() {}
    void on_unmake_null() {}
    void reset(const Position&) {}

    Value evaluate(const Position& pos) const;
};

static_assert(EvalPolicy<ClassicEval>);

}  // namespace horizon

#endif  // HORIZON_EVAL_H
