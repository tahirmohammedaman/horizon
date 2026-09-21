// HorizonNN: the network evaluation.
//
// Gen0 architecture (SPEC 8.1): a perspective network, 768 inputs -> 512
// hidden per side -> 1 output, SCReLU activation, int16 inference.
//
//   acc[side]  = ftBias + sum of ftWeights[feature] over the pieces on the
//                board, seen from `side` (see features.h)
//   out        = outBias + sum_i screlu(acc[stm])_i * w_i
//                        + sum_i screlu(acc[~stm])_i * w_{H+i}
//   centipawns = out * SCALE / (QA * QB)
//
// The accumulators are maintained incrementally: a move changes at most four
// feature columns, and adding and subtracting four columns is what makes a
// 768 x 512 layer affordable at every node. See NnueEval.
//
// The SIMD kernels are chosen at runtime (D14): the scalar path is the
// reference, and every vector path must agree with it *exactly*, which
// `nnue_parity_test` checks.

#ifndef HORIZON_NNUE_H
#define HORIZON_NNUE_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "horizon/eval.h"
#include "horizon/position.h"
#include "horizon/types.h"

namespace horizon::nnue {

constexpr int FEATURES = 768;
constexpr int HIDDEN = 512;
constexpr int QA = 255;
constexpr int QB = 64;
constexpr int SCALE = 400;

// The integer network, exactly as it is stored in a `.hnn` file.
struct Network {
    alignas(64) std::int16_t ftWeights[FEATURES * HIDDEN];  // feature-major
    alignas(64) std::int16_t ftBias[HIDDEN];
    alignas(64) std::int16_t outWeights[2 * HIDDEN];  // side to move first
    std::int32_t outBias;
};

struct NetInfo {
    std::string path;
    std::string description;  // free text the trainer wrote into the file
    std::uint64_t hash = 0;   // FNV-1a over the whole file
};

// Loads a network. On failure returns false and says why in `error`, and
// leaves whatever was loaded before in place.
bool load(const std::string& path, std::string& error);

// Installs an in-memory network. For tests, which want a net with known
// weights without writing a file.
void install(std::unique_ptr<Network> net, const NetInfo& info);

// The loaded network, or nullptr. Shared and read-only once loaded; a search
// takes its own reference at the start, so loading a new net mid-search
// cannot pull the weights out from under it.
std::shared_ptr<const Network> network();
NetInfo info();

// "a1b2c3d4" -- the first eight hex digits of the hash, for `id name`.
std::string short_hash();

// The whole-board evaluation, from scratch, on the active SIMD path. The
// reference that the incremental one is checked against.
Value evaluate_full(const Network& net, const Position& pos);

// ---------------------------------------------------------------------------
// SIMD paths
// ---------------------------------------------------------------------------
enum class Simd { Scalar, Avx2, Avx512 };

const char* name(Simd s);
bool supported(Simd s);               // by this CPU
std::vector<Simd> supported_paths();  // all of them, scalar first
Simd best_supported();

// The path every evaluation uses from now on. Defaults to the best the CPU
// supports; tests force each one in turn.
void set_simd(Simd s);
Simd active_simd();

// ---------------------------------------------------------------------------
// The evaluation policy
// ---------------------------------------------------------------------------
class NnueEval {
public:
    NnueEval();
    ~NnueEval();
    NnueEval(NnueEval&&) noexcept;
    NnueEval& operator=(NnueEval&&) noexcept;

    void on_make_move(const Position& pos, Move m);
    void on_unmake_move();
    void on_null_move();
    void on_unmake_null();
    void reset(const Position& pos);

    Value evaluate(const Position& pos);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace horizon::nnue

namespace horizon {
static_assert(EvalPolicy<nnue::NnueEval>);
}

#endif  // HORIZON_NNUE_H
