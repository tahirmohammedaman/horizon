#ifndef HORIZON_VERSION_H
#define HORIZON_VERSION_H

#include <string>

namespace horizon {

constexpr const char* VERSION = "0.1.0";

// Reported in the UCI `id name` line. Once the evaluations exist this also
// carries the active EvalMode and the NNUE net hash, so match logs are never
// ambiguous about what actually played.
inline std::string engine_id() { return std::string("Horizon ") + VERSION; }

inline const char* sliding_attack_backend() {
#ifdef HORIZON_PEXT
    return "pext";
#else
    return "magic";
#endif
}

}  // namespace horizon

#endif  // HORIZON_VERSION_H
