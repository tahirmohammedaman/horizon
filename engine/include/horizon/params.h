// Every tunable constant in the search, in one place.
//
// A parameter declared with HORIZON_PARAM is an ordinary compile-time constant
// in a normal build, and a mutable global registered as a UCI spin option when
// HORIZON_TUNE is defined. That is what lets the SPSA tuner walk the search's
// constants without a recompile per experiment, and it is why no search file
// is allowed to contain a bare magic number.
//
// The cost of doing this from the start is a macro; the cost of retrofitting
// it across a mature search is a week.

#ifndef HORIZON_PARAMS_H
#define HORIZON_PARAMS_H

#include <string>
#include <vector>

namespace horizon::params {

struct Tunable {
    std::string name;
    int* value;
    int min;
    int max;
};

// Empty unless HORIZON_TUNE is defined.
std::vector<Tunable>& registry();

// Returns false when no parameter of that name exists.
bool set(const std::string& name, int value);

#ifdef HORIZON_TUNE

struct Registrar {
    Registrar(const char* name, int* value, int min, int max);
};

#define HORIZON_PARAM(name, def, lo, hi) \
    inline int name = (def);             \
    inline const ::horizon::params::Registrar name##_registration_(#name, &name, (lo), (hi))

#else

#define HORIZON_PARAM(name, def, lo, hi) inline constexpr int name = (def)

#endif

// ---------------------------------------------------------------------------
// Search parameters
//
// Ranges are the bounds SPSA is allowed to explore, not hard limits on what is
// sensible. Keep them wide enough to be interesting and narrow enough that a
// perturbation cannot make the search unsound.
// ---------------------------------------------------------------------------

// Bonus for having the move at all. Small, but it is the difference between
// an evaluation that understands tempo and one that does not.
HORIZON_PARAM(tempo, 20, 0, 60);

// Quiescence search refuses a capture that cannot plausibly reach alpha even
// after allowing for this much positional slack.
HORIZON_PARAM(qsearch_delta_margin, 200, 0, 800);

// Aspiration windows. Too narrow and every iteration pays for a re-search;
// too wide and the window stops pruning anything. The first few iterations are
// too cheap and too volatile to be worth windowing at all.
HORIZON_PARAM(aspiration_delta, 25, 5, 200);
HORIZON_PARAM(aspiration_min_depth, 4, 2, 10);

// The soft time limit is stretched by this percentage when the best move
// changed during the last iteration -- an unstable answer is worth more time
// than a settled one.
HORIZON_PARAM(instability_extension_pct, 40, 0, 150);

}  // namespace horizon::params

#endif  // HORIZON_PARAMS_H
