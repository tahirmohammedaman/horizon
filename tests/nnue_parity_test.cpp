// nnue_parity_test: the int16 engine against the fp32 trainer (SPEC 8.3).
//
// A quantisation mistake -- a wrong scale, a transposed matrix, the two
// halves of the output layer swapped, a feature index off by a colour --
// does not crash anything. It produces an engine that evaluates every
// position plausibly and wrongly and plays a few hundred Elo weaker, and from
// the outside that looks exactly like a net that did not train well. So the
// rule (CLAUDE.md) is that this passes on every SIMD path before any NNUE
// strength measurement is trusted.
//
// The fixture is written by `train/dump_parity.py`: a net and a thousand
// positions, each with two expectations, because there are two questions:
//
//  - **Is the engine's arithmetic right?** Each position carries the integer
//    evaluation computed by `export.integer_eval`, an independent numpy
//    rendering of the same int16 pipeline. Every SIMD path must match it
//    exactly. No tolerance: integer arithmetic has no rounding to disagree
//    about, so any difference at all is a bug.
//  - **Does the integer net still say what the float net says?** Each
//    position also carries the fp32 PyTorch evaluation, and the engine must
//    land within a quantisation budget of it. A feature-layout or
//    weight-order mistake costs hundreds of centipawns here.
//
// A single tolerance against fp32 cannot do both jobs. The first smoke net
// lost a mean of 10 cp to quantisation alone -- as much as a subtle
// arithmetic bug would -- and the exact check is what showed it was
// quantisation.
//
// The fixture lives in HORIZON_PARITY_DIR (default `data/parity`), which is
// gitignored like every other net, so on a machine without one this test
// says so and passes vacuously. It is not optional where a strength
// measurement is being made.

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/nnue.h"
#include "horizon/position.h"

using namespace horizon;
using namespace horizon::nnue;

#ifndef HORIZON_PARITY_DIR
#define HORIZON_PARITY_DIR "data/parity"
#endif

namespace {

// The quantisation budget against fp32. Most of the cost is the output
// weights' rounding to 1/QB: its standard deviation is about
// SCALE / QB / sqrt(12) * sqrt(sum of activation^4) -- roughly 10 cp for a
// net whose hidden units are mostly active, less for a sparse one. A layout
// mistake is an order of magnitude past both bounds.
constexpr double MAX_MEAN_ERROR = 15.0;
constexpr double MAX_ERROR = 60.0;

struct Case {
    std::string fen;
    double fp32;
    Value exact;
};

std::vector<Case> read_positions(const std::string& path) {
    std::vector<Case> out;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) {
        if (line.empty() || line[0] == '#') continue;
        const auto a = line.find(';');
        const auto b = line.find(';', a + 1);
        out.push_back({line.substr(0, a - 1), std::stod(line.substr(a + 1, b - a - 1)),
                       Value(std::stoi(line.substr(b + 1)))});
    }
    return out;
}

}  // namespace

TEST_CASE("nnue_parity - int16 inference matches the fp32 trainer on every SIMD path") {
    const std::filesystem::path dir = HORIZON_PARITY_DIR;
    const auto net = dir / "net.hnn";
    const auto positions = dir / "positions.txt";

    if (!std::filesystem::exists(net) || !std::filesystem::exists(positions)) {
        MESSAGE("SKIPPED: no parity fixture in " << dir.string()
                                                 << " -- run train/dump_parity.py to make one");
        return;
    }

    std::string error;
    REQUIRE_MESSAGE(load(net.string(), error), error);

    const std::vector<Case> cases = read_positions(positions.string());
    REQUIRE(cases.size() >= 100);

    std::vector<Value> scalar;

    for (Simd path : supported_paths()) {
        set_simd(path);

        double total = 0.0, worst = 0.0;
        std::string worstFen;
        std::vector<Value> got;
        int inexact = 0;

        for (const Case& c : cases) {
            const Position pos(c.fen);
            const Value v = evaluate_full(*network(), pos);
            got.push_back(v);

            if (v != c.exact && inexact++ < 5)
                MESSAGE(std::string(name(path)) << " gives " << v << ", the integer reference "
                                                << c.exact << ", at " << c.fen);

            const double err = std::abs(double(v) - c.fp32);
            total += err;
            if (err > worst) {
                worst = err;
                worstFen = c.fen;
            }
        }

        const double mean = total / double(cases.size());
        MESSAGE(std::string(name(path))
                << ": " << cases.size() << " positions; against fp32, mean |error| " << mean
                << " cp, max " << worst << " cp at " << worstFen);

        CHECK_MESSAGE(inexact == 0, inexact << " positions differ from the integer reference");
        CHECK(mean <= MAX_MEAN_ERROR);
        CHECK(worst <= MAX_ERROR);

        // Against the float net there is a tolerance; between SIMD paths
        // there is none. See simd.h.
        if (path == Simd::Scalar)
            scalar = got;
        else
            CHECK(got == scalar);
    }

    set_simd(best_supported());
}
