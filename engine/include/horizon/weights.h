// The evaluation's tables, and the registry Texel tuning walks them through.
//
// This is `params.h`'s sibling, and the split between them is D29's: scalar
// weights are few and independent, so SPSA can walk them one at a time;
// tables are many and correlated, so a least-squares fit against a million
// positions is the right instrument for their shape. A parameter sweep
// walking a 64-entry piece-square table one value at a time would spend the
// whole project on it.
//
// A table declared with HORIZON_WEIGHTS is an ordinary compile-time constant
// in a normal build -- the release binary is byte for byte what it was --
// and a mutable global when HORIZON_TEXEL is defined, registered so the
// tuner can enumerate every table without being told what they are. When it
// is done it prints them back out in the shape the header declares them in,
// to be pasted in and measured by SPRT like any other change.
//
// Nothing here writes itself into the source. A fitted table is a patch, and
// a patch goes in when it passes a test (D8).

#ifndef HORIZON_WEIGHTS_H
#define HORIZON_WEIGHTS_H

#include <cstddef>
#include <string>
#include <vector>

#include "horizon/score.h"
#include "horizon/types.h"

// A `Score` is two `Value`s and nothing else, which is what lets the registry
// hold every table as a flat array of ints whether it was declared as a curve
// of Scores or a board of Values.
static_assert(sizeof(horizon::Score) == 2 * sizeof(horizon::Value));
static_assert(alignof(horizon::Score) == alignof(horizon::Value));

namespace horizon::weights {

// One registered table.
//
// `stride` is how many ints make up one printed row -- 2 for a curve of
// Scores, 8 for a piece-square table written out like a board -- so the
// tuner's output looks like the source it replaces rather than like a dump.
struct Table {
    std::string name;
    Value* values;
    int count;   // ints, not entries
    int stride;  // ints per printed row
};

// Empty unless HORIZON_TEXEL is defined.
std::vector<Table>& registry();

// Recompute anything derived from a registered table.
//
// The piece-square tables are flipped and negated into a per-piece lookup
// once, and that lookup is what the evaluation reads. Changing the source
// tables without calling this leaves the evaluation using the old numbers,
// silently and with no way to tell from the outside -- so the tuner calls it
// after every perturbation and there is a test that it has to.
void rebuild();

// Only what index `i` of `table` feeds. The tuner perturbs one integer at a
// time, a million times over, so the difference between this and a full
// rebuild is the difference between a minute and an afternoon.
void rebuild(const Table& table, int index);

#ifdef HORIZON_TEXEL

struct Registrar {
    Registrar(const char* name, Value* values, int count, int stride);
};

// Mutable, so the tuner can move them -- and so is anything derived from
// them.
#define HORIZON_WEIGHTS(type, name) inline type name[]
#define HORIZON_WEIGHTS_CONST inline

// Registration goes after the definition, because the array's size is only
// known then. `stride` is the printed row width.
#define HORIZON_REGISTER_WEIGHTS(name, stride)                                       \
    inline const ::horizon::weights::Registrar name##_weight_registration_(          \
        #name, reinterpret_cast<::horizon::Value*>(&(name)[0]),                      \
        int(sizeof(name) / sizeof(::horizon::Value)), (stride))

#else

#define HORIZON_WEIGHTS(type, name) inline constexpr type name[]
#define HORIZON_WEIGHTS_CONST inline constexpr
#define HORIZON_REGISTER_WEIGHTS(name, stride) static_assert(true, #name)

#endif

// True in a tuning build. Used where the evaluation has to stop caching --
// a pawn hash table keyed on the pawn structure is exactly wrong when the
// weights change underneath it, and the failure mode is a tuner that
// measures a stale evaluation and converges confidently on nothing.
#ifdef HORIZON_TEXEL
inline constexpr bool TUNING = true;
#else
inline constexpr bool TUNING = false;
#endif

}  // namespace horizon::weights

#endif  // HORIZON_WEIGHTS_H
