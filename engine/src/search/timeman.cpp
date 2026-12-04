#include "horizon/timeman.h"

#include <algorithm>

#include "horizon/params.h"
#include "horizon/search.h"

namespace horizon::search {

bool TimeManager::soft_expired(bool unstable) const {
    if (unlimited_) return false;

    std::int64_t limit = soft_;
    if (unstable) limit += limit * params::instability_extension_pct / 100;

    // Never past the hard limit: that budget is what stops the engine losing
    // on time, and it is not negotiable.
    return elapsed() >= std::min(limit, hard_);
}

void TimeManager::init(const Limits& limits, Color us, TimePoint start) {
    start_ = start;
    unlimited_ = true;
    soft_ = hard_ = 0;

    if (limits.infinite || !limits.use_time_management()) return;

    unlimited_ = false;

    if (limits.movetime) {
        // `movetime` is an instruction, not a budget to divide up. The small
        // reserve is for the time between deciding and the move arriving.
        soft_ = hard_ =
            std::max<std::int64_t>(1, limits.movetime - params::time_movetime_reserve_ms);
        return;
    }

    const std::int64_t remaining = std::max<std::int64_t>(1, limits.time[us]);
    const std::int64_t increment = limits.inc[us];

    // Assume the game has this many moves left when the GUI does not say.
    // Sudden-death games get the more cautious figure.
    const std::int64_t movesToGo =
        limits.movestogo ? std::min(limits.movestogo, params::time_moves_to_go_max)
                         : params::time_moves_to_go;

    // Overhead covers process scheduling and the pipe to the GUI. Losing on
    // time is worth far more than the last few milliseconds of search.
    const std::int64_t usable = std::max<std::int64_t>(1, remaining - params::time_overhead_ms);

    soft_ = usable / movesToGo + increment * params::time_inc_pct / 100;
    hard_ = usable / params::time_hard_divisor;

    soft_ = std::clamp<std::int64_t>(soft_, 1, usable);
    hard_ = std::clamp<std::int64_t>(hard_, soft_, usable);
}

}  // namespace horizon::search
