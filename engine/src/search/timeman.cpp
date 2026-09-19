#include "horizon/timeman.h"

#include <algorithm>

#include "horizon/search.h"

namespace horizon::search {

void TimeManager::init(const Limits& limits, Color us, TimePoint start) {
    start_ = start;
    unlimited_ = true;
    soft_ = hard_ = 0;

    if (limits.infinite || !limits.use_time_management()) return;

    unlimited_ = false;

    if (limits.movetime) {
        // `movetime` is an instruction, not a budget to divide up. The small
        // reserve is for the time between deciding and the move arriving.
        soft_ = hard_ = std::max<std::int64_t>(1, limits.movetime - 10);
        return;
    }

    const std::int64_t remaining = std::max<std::int64_t>(1, limits.time[us]);
    const std::int64_t increment = limits.inc[us];

    // Assume the game has this many moves left when the GUI does not say.
    // Sudden-death games get the more cautious figure.
    const std::int64_t movesToGo = limits.movestogo ? std::min(limits.movestogo, 40) : 30;

    // Overhead covers process scheduling and the pipe to the GUI. Losing on
    // time is worth far more than the last few milliseconds of search.
    constexpr std::int64_t overhead = 20;
    const std::int64_t usable = std::max<std::int64_t>(1, remaining - overhead);

    soft_ = usable / movesToGo + increment * 3 / 4;
    hard_ = usable / 4;

    soft_ = std::clamp<std::int64_t>(soft_, 1, usable);
    hard_ = std::clamp<std::int64_t>(hard_, soft_, usable);
}

}  // namespace horizon::search
