// Time management.
//
// Two limits, not one. The soft limit decides whether to start another
// iteration; the hard limit aborts the one in progress. Searching is only
// worth starting if it is likely to finish, and abandoning a half-finished
// iteration wastes everything it cost.
//
// M3 keeps the allocation deliberately plain. M4 adds the part that matters:
// extending the soft limit when the best move keeps changing, which is worth
// real Elo and needs the search to report instability.

#ifndef HORIZON_TIMEMAN_H
#define HORIZON_TIMEMAN_H

#include <chrono>
#include <cstdint>

#include "horizon/types.h"

namespace horizon::search {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

inline TimePoint now() { return Clock::now(); }

inline std::int64_t elapsed_ms(TimePoint since) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(now() - since).count();
}

struct Limits;

class TimeManager {
public:
    // `start` is passed in rather than taken here so that the clock starts
    // when the command arrived, not when the search got around to setting up.
    void init(const Limits& limits, Color us, TimePoint start);

    std::int64_t elapsed() const { return elapsed_ms(start_); }
    std::int64_t soft() const { return soft_; }
    std::int64_t hard() const { return hard_; }

    bool unlimited() const { return unlimited_; }

    // `unstable` says the best move changed during the last iteration, which
    // buys extra time: an answer that is still moving is the one most worth
    // spending on.
    bool soft_expired(bool unstable = false) const;
    bool hard_expired() const { return !unlimited_ && elapsed() >= hard_; }

private:
    TimePoint start_{};
    std::int64_t soft_ = 0;
    std::int64_t hard_ = 0;
    bool unlimited_ = true;
};

}  // namespace horizon::search

#endif  // HORIZON_TIMEMAN_H
