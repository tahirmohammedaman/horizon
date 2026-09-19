// xorshift64* PRNG.
//
// Deliberately not <random>: this needs to be trivially reproducible across
// compilers and standard library versions, because the Zobrist keys and the
// magic numbers it generates must be identical everywhere. libstdc++ and
// libc++ disagree about the output of several <random> distributions.

#ifndef HORIZON_RANDOM_H
#define HORIZON_RANDOM_H

#include <cassert>
#include <cstdint>

namespace horizon {

class PRNG {
public:
    explicit constexpr PRNG(std::uint64_t seed) : s_(seed) { assert(seed); }

    template <typename T>
    constexpr T rand() {
        return T(rand64());
    }

    // Magic candidates want few set bits: ANDing three draws leaves roughly
    // an eighth of them, which finds working magics far faster than a
    // uniform draw does.
    template <typename T>
    constexpr T sparse_rand() {
        return T(rand64() & rand64() & rand64());
    }

private:
    constexpr std::uint64_t rand64() {
        s_ ^= s_ >> 12;
        s_ ^= s_ << 25;
        s_ ^= s_ >> 27;
        return s_ * 2685821657736338717ULL;
    }

    std::uint64_t s_;
};

}  // namespace horizon

#endif  // HORIZON_RANDOM_H
