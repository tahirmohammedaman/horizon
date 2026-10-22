// Texel tuning: fitting the evaluation's tables to the results of real games.
//
// The method is the usual one. Take a large set of quiet positions, each
// labelled with the result of the game it came from, squash the evaluation
// through a logistic and minimise
//
//     E(theta) = mean over positions of ( sigmoid(K * eval) - result )^2
//
// What is worth explaining is how the gradient is computed, because the
// obvious way does not work and the way round it is also the verification.
//
// **The evaluation is linear in every weight this tunes.** Each term is a
// table entry added some whole number of times, and the middlegame and
// endgame halves are blended once at the end. So for any position,
//
//     eval(theta) = eval(theta0) + sum_i c_i * (theta_i - theta0_i)
//
// with coefficients c_i that do not depend on theta at all. Extract them
// once and the fit never needs to look at a chessboard again -- which turns
// a hundred epochs over a million positions from an afternoon into a minute.
//
// **The coefficients are extracted numerically, not by instrumenting the
// evaluation.** Perturb one integer, evaluate, take the difference. That
// needs no trace code threaded through every term -- which is the usual way
// and is a second implementation of the evaluation that has to be kept in
// step with the first.
//
// It does need care with the one division the evaluation performs, and the
// care turned out to be subtler than it looks.
//
// `interpolate` divides the blended score by 24. So perturbing a middlegame
// weight by 1 usually changes nothing at all -- the difference is phase/24,
// and integer division throws it away. The obvious fix is to perturb by
// exactly 24, on the reasoning that (a + 24p)/24 == a/24 + p.
//
// That reasoning is wrong, and wrong by exactly one centipawn. C++ integer
// division truncates toward *zero*, not downward, so it is not invariant
// under translation across zero: -50/24 is -2, and (-50 + 72)/24 is 0, not
// -2 + 3. Every coefficient measured with a single step is therefore right
// or one too small, unpredictably -- and a model built from forty of them
// per position is off by ten centipawns, which is exactly what the first
// run of `--verify` reported.
//
// (Truncation is the right behaviour for the evaluation: it makes
// interpolate(-s) == -interpolate(s), which is what keeps the evaluation
// symmetric between the colours. The rounding is the measurement's problem,
// not the evaluation's.)
//
// So the step is 24 x SCALE, and the coefficient is the difference divided
// by SCALE and rounded. The coefficient is a whole number -- it is a count
// of pieces times a phase -- so dividing a value that is off by at most one
// by eight and rounding recovers it exactly.
//
// What is left is a single truncation of a single division, worth at most
// one centipawn on the whole evaluation, which is why `--verify` displaces
// by whole multiples of 24 and allows exactly that and nothing more.
//
// **Linearity is checked, not assumed.** `--verify` takes random positions
// and random displacements, and compares the real evaluation against the one
// the coefficients predict. If a term is not linear in a weight -- king
// safety is quadratic in its attack weights, which is exactly why those live
// in `params.h` for SPSA instead -- this says so with a number rather than
// letting the fit quietly converge on a model of something else.
//
// What is not tuned here, and why:
//
//  - **King attack weights** are squared before they reach the score. Not
//    linear, so not Texel's; SPSA walks them.
//  - **The material values** in `types.h` are also SEE's notion of what a
//    piece is worth and are maintained incrementally by the position. They
//    are not purely an evaluation weight, so moving them is a search change
//    as well as an evaluation one. The piece-square tables can absorb a
//    material adjustment anyway -- adding a constant to all 64 squares of a
//    table is exactly that -- so the tuner reports each table's mean as the
//    material change it implies.
//  - **The endgame halves of the shelter and storm tables**, which are held
//    at zero. That is a design claim (there is nothing to be sheltered from
//    once the queens are off) with a test asserting it, and a least-squares
//    fit quietly overturning a design claim is the shape of mistake D30 and
//    D31 are both about. If it is wrong it deserves its own measurement.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "horizon/eval.h"
#include "horizon/position.h"
#include "horizon/random.h"
#include "horizon/score.h"
#include "horizon/weights.h"

#include "tools.h"

namespace horizon::tools {

#ifndef HORIZON_TEXEL

int texel(const std::vector<std::string>&, std::ostream& out) {
    out << "This build has fixed evaluation tables, so there is nothing to tune.\n"
        << "Configure one that does not:\n\n"
        << "  HORIZON_BUILD_DIR=texel scripts/build.sh Release -DHORIZON_TEXEL=ON\n";
    return 2;
}

#else

namespace {

// A perturbation of one weight, big enough that the truncation in
// `interpolate` divides out of the answer. See the note at the top.
constexpr int SCALE = 8;
constexpr int STEP = PHASE_MIDGAME * SCALE;

// One truncation of one division by 24, and nothing else. Displacements in
// the verification are whole multiples of 24, so there is no second source
// of rounding to argue about and anything past a centipawn is real.
constexpr double TOLERANCE = 1.0;

// A displacement the model must predict to within TOLERANCE. Multiples of
// 24, so the predicted change is a whole number of centipawns.
int displacement(PRNG& rng) {
    return PHASE_MIDGAME * (int(rng.rand<std::uint64_t>() % 21) - 10);
}

struct Options {
    std::string data;
    std::string out;
    int epochs = 300;
    int threads = 1;
    double lr = 1.0;
    double k = 0.0;  // 0 means fit it
    int verify = 0;
    std::uint64_t limit = 0;  // 0 means all
    bool freezeShelterEg = true;

    // A weight seen in fewer positions than this is held at its
    // hand-authored value. See the note on support below.
    int minSupport = 2000;

    // Hold every piece-square table's mean where it started. See the note
    // in the epoch loop.
    bool fixMaterial = true;

    // How hard the fit is pulled back toward the hand-authored values. See
    // the note on the gradient.
    double prior = 0.0;

    // One game in `holdout` is kept out of the fit and used only to decide
    // when to stop. Split by *game*, never by position -- see the note on
    // validation below.
    int holdout = 8;

    // How much of the target is the search's score rather than the game's
    // result. 0 fits results only, which is the classic Texel objective and
    // the noisiest.
    double lambda = 0.5;
};

// ---------------------------------------------------------------------------
// The parameter vector
// ---------------------------------------------------------------------------

// One tunable integer: which registered table it belongs to and where.
struct Slot {
    int table;
    int index;
};

struct Model {
    std::vector<Slot> slots;
    std::vector<double> theta;  // the live values, as doubles
    std::vector<double> initial;
};

bool frozen(const weights::Table& table, int index, const Options& opt) {
    // Shelter and storm are Score pairs; odd indices are the endgame half.
    if (!opt.freezeShelterEg) return false;
    if (table.name != "Shelter" && table.name != "Storm") return false;
    return index % 2 == 1;
}

Model build_model(const Options& opt) {
    Model model;
    const auto& registry = weights::registry();

    for (int t = 0; t < int(registry.size()); ++t)
        for (int i = 0; i < registry[t].count; ++i) {
            if (frozen(registry[t], i, opt)) continue;
            model.slots.push_back(Slot{t, i});
            model.theta.push_back(double(registry[t].values[i]));
        }

    model.initial = model.theta;
    return model;
}

// Write the (rounded) parameter vector back into the evaluation's tables.
void apply(const Model& model) {
    auto& registry = weights::registry();
    for (std::size_t p = 0; p < model.slots.size(); ++p) {
        const Slot& slot = model.slots[p];
        registry[slot.table].values[slot.index] = Value(std::lround(model.theta[p]));
    }
    weights::rebuild();
}

// ---------------------------------------------------------------------------
// The data
// ---------------------------------------------------------------------------

// One position, reduced to the only thing the fit needs: what the
// evaluation was, and how it moves.
//
// The stored number is how much the evaluation's *numerator* moves per unit
// of the weight -- a count of pieces times a phase, so a whole number,
// exactly representable in a float. The division by 24 happens once, at the
// end, exactly as the evaluation does it.
struct Entry {
    // What the fit is asked to reproduce: a blend of the game's result and
    // the search's own score. See `--lambda`.
    double target = 0.5;
    double result = 0.5;
    double base = 0.0;  // eval at the initial weights, White's point of view
    bool validation = false;
    std::vector<std::pair<std::uint16_t, float> > coeffs;

    double eval(const std::vector<double>& theta, const std::vector<double>& initial) const {
        double sum = 0.0;
        for (const auto& [index, raw] : coeffs) sum += raw * (theta[index] - initial[index]);
        return base + sum / PHASE_MIDGAME;
    }
};

// `<fen> ; <result> ; <score> ; <game>`. The score and the game id are both
// optional, so an older file still reads -- without a game id there is no
// honest validation split, and the tuner says so rather than inventing one.
std::vector<std::string> read_fens(const std::string& path, std::vector<double>& results,
                                   std::vector<double>& scores,
                                   std::vector<std::uint64_t>& games, std::uint64_t limit,
                                   std::ostream& out) {
    std::vector<std::string> fens;
    std::ifstream file(path);

    if (!file) {
        out << "could not open " << path << "\n";
        return fens;
    }

    std::string line;
    int malformed = 0;

    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        const std::size_t sep = line.find(';');
        if (sep == std::string::npos) {
            ++malformed;
            continue;
        }

        std::istringstream rest(line.substr(sep + 1));
        std::vector<std::string> fields;
        for (std::string token; rest >> token;)
            if (token != ";") fields.push_back(token);

        if (fields.empty()) {
            ++malformed;
            continue;
        }

        double result = -1.0;
        std::istringstream(fields[0]) >> result;
        if (result < 0.0 || result > 1.0) {
            ++malformed;
            continue;
        }

        // No score means "the result is all we have", which the blend
        // handles by weighting it at zero for this position.
        double score = 0.0;
        bool haveScore = false;
        if (fields.size() >= 2) {
            std::istringstream(fields[1]) >> score;
            haveScore = true;
        }

        std::uint64_t game = fens.size();  // no id: every position its own game
        if (fields.size() >= 3) std::istringstream(fields[2]) >> game;

        std::string fen = line.substr(0, sep);
        while (!fen.empty() && fen.back() == ' ') fen.pop_back();

        fens.push_back(std::move(fen));
        results.push_back(result);
        scores.push_back(haveScore ? score : std::numeric_limits<double>::quiet_NaN());
        games.push_back(game);

        if (limit && fens.size() >= limit) break;
    }

    if (malformed) out << "skipped " << malformed << " malformed lines\n";
    return fens;
}

// White's point of view, always. `evaluate` answers from the side to move's,
// which would make the fit's notion of "who is winning" depend on whose turn
// it is.
double eval_white(ClassicEval& eval, const Position& pos) {
    const Value value = eval.evaluate(pos);
    return double(pos.side_to_move() == WHITE ? value : -value);
}

// One position's coefficients, by perturbing every tunable integer in turn.
void extract(ClassicEval& eval, const Position& pos, const Model& model, Entry& entry) {
    auto& registry = weights::registry();

    entry.base = eval_white(eval, pos);

    for (std::size_t p = 0; p < model.slots.size(); ++p) {
        const Slot& slot = model.slots[p];
        Value& cell = registry[slot.table].values[slot.index];

        const Value saved = cell;
        cell = Value(saved + STEP);
        weights::rebuild(registry[slot.table], slot.index);

        const double moved = eval_white(eval, pos);

        cell = saved;
        weights::rebuild(registry[slot.table], slot.index);

        // Divide the scaling back out and round: the coefficient is a count
        // of pieces times a phase, so it is a whole number, and rounding
        // recovers it exactly from a measurement that is off by at most one.
        const double raw = std::llround((moved - entry.base) / double(SCALE));
        if (raw != 0.0) entry.coeffs.emplace_back(std::uint16_t(p), float(raw));
    }

    entry.coeffs.shrink_to_fit();
}

// ---------------------------------------------------------------------------
// The fit
// ---------------------------------------------------------------------------

double sigmoid(double k, double eval) { return 1.0 / (1.0 + std::exp(-k * eval / 400.0)); }

double error(const std::vector<Entry>& data, const Model& model, double k, int threads,
             bool validation) {
    std::vector<double> partial(threads, 0.0);
    std::vector<std::uint64_t> counted(threads, 0);
    std::vector<std::thread> workers;

    for (int t = 0; t < threads; ++t)
        workers.emplace_back([&, t] {
            double sum = 0.0;
            std::uint64_t n = 0;
            for (std::size_t i = t; i < data.size(); i += threads) {
                if (data[i].validation != validation) continue;
                const double d =
                    sigmoid(k, data[i].eval(model.theta, model.initial)) - data[i].target;
                sum += d * d;
                ++n;
            }
            partial[t] = sum;
            counted[t] = n;
        });

    for (std::thread& w : workers) w.join();

    const std::uint64_t n = std::accumulate(counted.begin(), counted.end(), std::uint64_t(0));
    return n ? std::accumulate(partial.begin(), partial.end(), 0.0) / double(n) : 0.0;
}

// K sets how many centipawns a win is worth. Fitted first and then held: it
// is a property of the data, and letting it move with the weights lets the
// fit reduce the error by rescaling rather than by learning anything.
double fit_k(const std::vector<Entry>& data, const Model& model, int threads,
             std::ostream& out) {
    double lo = 0.2, hi = 4.0;

    for (int i = 0; i < 24; ++i) {
        const double a = lo + (hi - lo) / 3.0;
        const double b = hi - (hi - lo) / 3.0;
        if (error(data, model, a, threads, false) < error(data, model, b, threads, false))
            hi = b;
        else
            lo = a;
    }

    const double k = (lo + hi) / 2.0;
    out << "K = " << std::fixed << std::setprecision(4) << k << "   (error "
        << std::setprecision(6) << error(data, model, k, threads, false) << ")\n";
    return k;
}

// d E / d theta_j, accumulated over every position, plus the pull back
// toward where the weights started.
//
// **The pull is not a detail.** A fit with none of it minimises its
// objective and loses Elo: measured at -26 +/- 29, while the same fit
// applied at half strength measured +60 +/- 33. The objective is a proxy --
// a logistic fit to game results over positions this engine chose itself --
// and a proxy optimised to convergence is optimised past the point where it
// still stands for the thing you wanted.
//
// What the pull does that a uniform shrink does not: at the fixed point,
// theta - initial is the data gradient divided by `prior`, so a weight the
// data has a lot to say about still travels a long way and one it barely
// constrains stays put. The hand-authored values are a prior in the
// ordinary sense, and this is the ordinary way to use one.
void gradient(const std::vector<Entry>& data, const Model& model, double k, int threads,
              double prior, std::vector<double>& grad) {
    std::vector<std::vector<double> > partial(threads,
                                              std::vector<double>(model.theta.size(), 0.0));
    std::vector<std::thread> workers;

    // The 1/24 is the division `Entry::eval` postpones; see the note there.
    std::uint64_t training = 0;
    for (const Entry& e : data)
        if (!e.validation) ++training;

    const double scale = 2.0 * k / (400.0 * PHASE_MIDGAME * double(training ? training : 1));

    for (int t = 0; t < threads; ++t)
        workers.emplace_back([&, t] {
            std::vector<double>& mine = partial[t];
            for (std::size_t i = t; i < data.size(); i += threads) {
                const Entry& entry = data[i];
                if (entry.validation) continue;
                const double s = sigmoid(k, entry.eval(model.theta, model.initial));
                // d/dx of (sigmoid(x) - r)^2, with the constant factors
                // pulled out into `scale`.
                const double outer = (s - entry.target) * s * (1.0 - s);
                for (const auto& [index, raw] : entry.coeffs) mine[index] += outer * raw;
            }
        });

    for (std::thread& w : workers) w.join();

    std::fill(grad.begin(), grad.end(), 0.0);
    for (const auto& mine : partial)
        for (std::size_t j = 0; j < grad.size(); ++j) grad[j] += scale * mine[j];

    if (prior > 0.0)
        for (std::size_t j = 0; j < grad.size(); ++j)
            grad[j] += prior * (model.theta[j] - model.initial[j]);
}

// Put every piece-square table's mean back where it started.
//
// `psqt.h` says the tables hold *positional deltas only*, centred near zero,
// with the material value added separately -- so that changing what a piece
// is worth does not silently change where it wants to stand. A free fit
// breaks that: the only way it can say "a rook is worth more in the
// endgame" is to lift all 64 squares of the rook's endgame table together,
// and it does.
//
// That would be fine if the evaluation were the only reader, but it is not.
// `PieceValue` is also what SEE prices an exchange with, what delta pruning
// measures its margin against, and what the position maintains
// incrementally. A fit that moves the evaluation's idea of a rook by 34
// centipawns and leaves the search's idea of it at 500 has made the two
// disagree, and the search prunes on the difference.
//
// So the fit is projected back onto the constraint after every step: it may
// move a table's *shape* freely and may not move its mean. What it wanted
// to say about material is reported instead, as a number to act on
// deliberately rather than one to absorb by accident.
void recentre(Model& model, const std::vector<double>& target) {
    const auto& registry = weights::registry();

    std::vector<double> sum(registry.size(), 0.0);
    std::vector<int> count(registry.size(), 0);

    for (std::size_t p = 0; p < model.slots.size(); ++p) {
        const Slot& slot = model.slots[p];
        if (registry[slot.table].stride != 8) continue;
        sum[slot.table] += model.theta[p];
        ++count[slot.table];
    }

    for (std::size_t p = 0; p < model.slots.size(); ++p) {
        const Slot& slot = model.slots[p];
        if (registry[slot.table].stride != 8 || count[slot.table] == 0) continue;
        model.theta[p] -= sum[slot.table] / count[slot.table] - target[slot.table];
    }
}

std::vector<double> table_means(const Model& model) {
    const auto& registry = weights::registry();
    std::vector<double> sum(registry.size(), 0.0);
    std::vector<int> count(registry.size(), 0);

    for (std::size_t p = 0; p < model.slots.size(); ++p) {
        const Slot& slot = model.slots[p];
        sum[slot.table] += model.initial[p];
        ++count[slot.table];
    }

    for (std::size_t t = 0; t < registry.size(); ++t)
        if (count[t]) sum[t] /= count[t];

    return sum;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

void print_table(std::ostream& os, const weights::Table& table) {
    os << "// " << table.name << "\n";

    const bool pairs = table.stride == 2;
    const int perRow = pairs ? 8 : table.stride;  // eight Scores, or eight ints

    for (int i = 0; i < table.count;) {
        os << "   ";
        for (int n = 0; n < perRow && i < table.count; ++n) {
            if (pairs) {
                os << " {" << std::setw(4) << table.values[i] << ","  //
                   << std::setw(4) << table.values[i + 1] << "},";
                i += 2;
            } else {
                os << std::setw(5) << table.values[i] << ",";
                i += 1;
            }
        }
        os << "\n";
    }
    os << "\n";
}

void report(std::ostream& os, const Model& model, const std::vector<double>& means) {
    const auto& registry = weights::registry();

    os << "// Fitted by `horizon texel`. Paste into the evaluation's headers,\n"
       << "// rebuild, and SPRT it -- a fitted table is a patch like any other.\n\n";

    for (const weights::Table& table : registry) print_table(os, table);

    // Each piece-square table's mean is the material adjustment the fit
    // wanted but could not ask for, since the material values are not
    // tunable here. Worth printing: a table that has drifted 30 centipawns
    // off centre is the fit saying a piece is worth 30 more than it is told.
    os << "// Each piece-square table's mean, and where it started. A gap is the\n"
       << "// material adjustment the fit wanted and could not make -- see the note\n"
       << "// on `recentre`. With --free-material these drift; without it they do not.\n";

    int t = 0;
    for (const weights::Table& table : registry) {
        if (table.stride != 8) {
            ++t;
            continue;
        }
        const double mean =
            std::accumulate(table.values, table.values + table.count, 0.0) / table.count;
        os << "//   " << std::setw(10) << table.name << "  " << std::fixed
           << std::setprecision(1) << std::setw(7) << mean << "   was " << std::setw(7)
           << means[t] << "\n";
        ++t;
    }

    int moved = 0;
    double travelled = 0.0;
    double furthest = 0.0;

    for (std::size_t p = 0; p < model.theta.size(); ++p) {
        const double delta = std::abs(model.theta[p] - model.initial[p]);
        if (std::lround(model.theta[p]) != std::lround(model.initial[p])) ++moved;
        travelled += delta;
        furthest = std::max(furthest, delta);
    }

    os << "//\n// " << moved << " of " << model.theta.size() << " weights moved; mean "
       << std::setprecision(1) << travelled / double(model.theta.size())
       << " centipawns, furthest " << furthest << ".\n";
}

// ---------------------------------------------------------------------------

bool parse(const std::vector<std::string>& args, Options& opt, std::ostream& out) {
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next = [&](auto& field) {
            if (i + 1 >= args.size()) return false;
            std::istringstream(args[++i]) >> field;
            return true;
        };

        bool ok = true;
        if (a == "--data")
            ok = next(opt.data);
        else if (a == "--out")
            ok = next(opt.out);
        else if (a == "--epochs")
            ok = next(opt.epochs);
        else if (a == "--threads")
            ok = next(opt.threads);
        else if (a == "--lr")
            ok = next(opt.lr);
        else if (a == "--k")
            ok = next(opt.k);
        else if (a == "--verify")
            ok = next(opt.verify);
        else if (a == "--limit")
            ok = next(opt.limit);
        else if (a == "--min-support")
            ok = next(opt.minSupport);
        else if (a == "--holdout")
            ok = next(opt.holdout);
        else if (a == "--lambda")
            ok = next(opt.lambda);
        else if (a == "--tune-shelter-eg")
            opt.freezeShelterEg = false;
        else if (a == "--free-material")
            opt.fixMaterial = false;
        else if (a == "--prior")
            ok = next(opt.prior);
        else {
            out << "unknown option: " << a << "\n";
            return false;
        }

        if (!ok) {
            out << a << " needs a value\n";
            return false;
        }
    }

    opt.threads = std::max(1, opt.threads);
    return true;
}

// Does the linear model actually describe the evaluation? Random positions,
// random displacements, the real evaluation against the predicted one.
//
// This is the test that the whole method rests on, and it is cheap. Without
// it a nonlinear term would simply be fitted badly, and the only symptom
// would be a tuned evaluation that fails its SPRT for no visible reason.
int verify(const std::vector<std::string>& fens, Model& model, int samples, std::ostream& out) {
    ClassicEval eval;
    PRNG rng(20260920ULL);

    double worst = 0.0;
    double total = 0.0;
    int checked = 0;

    for (int n = 0; n < samples && !fens.empty(); ++n) {
        Position pos(fens[rng.rand<std::uint64_t>() % fens.size()]);

        Entry entry;
        extract(eval, pos, model, entry);

        std::vector<double> moved = model.theta;
        for (double& value : moved) value += displacement(rng);

        const double predicted = entry.eval(moved, model.initial);

        const std::vector<double> saved = model.theta;
        model.theta = moved;
        apply(model);
        const double actual = eval_white(eval, pos);
        model.theta = saved;
        apply(model);

        const double diff = std::abs(actual - predicted);
        worst = std::max(worst, diff);
        total += diff;
        ++checked;
    }

    out << "linearity: " << checked << " positions, mean error " << std::fixed
        << std::setprecision(3) << (checked ? total / checked : 0.0) << " cp, worst " << worst
        << " cp\n";

    if (worst <= TOLERANCE) {
        out << "  linear to within the one truncation the evaluation performs.\n";
        return 0;
    }

    out << "  NOT linear. Isolating...\n";

    // First by table, then by weight. A table that is fine on its own and
    // wrong in company points at an interaction -- a cap, a clamp, a
    // comparison -- rather than at a nonlinear term.
    {
        const auto& registry = weights::registry();
        for (int t = 0; t < int(registry.size()); ++t) {
            double tableWorst = 0.0;

            for (int n = 0; n < samples && !fens.empty(); ++n) {
                Position pos(fens[rng.rand<std::uint64_t>() % fens.size()]);

                Entry entry;
                extract(eval, pos, model, entry);

                std::vector<double> moved = model.theta;
                for (std::size_t p = 0; p < model.slots.size(); ++p)
                    if (model.slots[p].table == t) moved[p] += displacement(rng);

                const double predicted = entry.eval(moved, model.initial);

                const std::vector<double> saved = model.theta;
                model.theta = moved;
                apply(model);
                const double actual = eval_white(eval, pos);
                model.theta = saved;
                apply(model);

                tableWorst = std::max(tableWorst, std::abs(actual - predicted));
            }

            if (tableWorst > TOLERANCE)
                out << "  table " << registry[t].name << ": worst " << tableWorst << " cp\n";
        }
    }

    // Displacing every weight at once says there is a problem; displacing
    // one at a time says which. Worth the second pass: "the evaluation is
    // not linear" is not actionable and "QueenMobility[7].eg is not" is.
    const auto& registry = weights::registry();
    std::vector<double> offence(model.theta.size(), 0.0);

    for (int n = 0; n < samples && !fens.empty(); ++n) {
        Position pos(fens[rng.rand<std::uint64_t>() % fens.size()]);

        Entry entry;
        extract(eval, pos, model, entry);

        for (const auto& [index, raw] : entry.coeffs) {
            const double delta = 4 * PHASE_MIDGAME;

            std::vector<double> moved = model.theta;
            moved[index] += delta;

            const double predicted = entry.base + raw * delta / PHASE_MIDGAME;

            const std::vector<double> saved = model.theta;
            model.theta = moved;
            apply(model);
            const double actual = eval_white(eval, pos);
            model.theta = saved;
            apply(model);

            offence[index] = std::max(offence[index], std::abs(actual - predicted));
        }
    }

    std::vector<std::size_t> order(offence.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(),
              [&](std::size_t a, std::size_t b) { return offence[a] > offence[b]; });

    for (std::size_t n = 0; n < order.size() && n < 12; ++n) {
        const std::size_t p = order[n];
        if (offence[p] <= TOLERANCE) break;
        const Slot& slot = model.slots[p];
        out << "  " << registry[slot.table].name << "[" << slot.index << "]  worst "
            << offence[p] << " cp\n";
    }

    out << "  A weight the evaluation is not linear in belongs in params.h, for SPSA.\n";
    return 1;
}

}  // namespace

int texel(const std::vector<std::string>& args, std::ostream& out) {
    Options opt;
    if (!parse(args, opt, out)) return 2;

    if (opt.data.empty()) {
        out << "usage: horizon texel --data <file.epd> [--out tuned.h] [--epochs N]\n"
               "                     [--threads T] [--lr X] [--k K] [--verify N] [--limit N]\n"
               "                     [--min-support N] [--holdout N] [--lambda L]\n"
               "                     [--tune-shelter-eg] [--free-material] [--prior P]\n";
        return 2;
    }

    Model model = build_model(opt);
    out << model.slots.size() << " tunable weights across " << weights::registry().size()
        << " tables\n";

    std::vector<double> results;
    std::vector<double> scores;
    std::vector<std::uint64_t> games;
    const std::vector<std::string> fens =
        read_fens(opt.data, results, scores, games, opt.limit, out);
    if (fens.empty()) {
        out << "no positions\n";
        return 1;
    }

    std::uint64_t distinct = 0;
    {
        std::vector<std::uint64_t> seen = games;
        std::sort(seen.begin(), seen.end());
        seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
        distinct = seen.size();
    }

    out << fens.size() << " positions from " << distinct << " games in " << opt.data << "\n";

    if (opt.verify > 0 && verify(fens, model, opt.verify, out) != 0) return 1;

    // -- the validation split ----------------------------------------------
    //
    // Split by game, never by position. Positions from one game carry the
    // same label and are strongly correlated with each other, so a
    // position-wise split puts near-copies of a training position into the
    // validation set and the validation error stops being able to detect
    // overfitting at all -- which is the one job it has.
    //
    // This is the same mistake in a different place as the one that
    // produced the first fit: treating correlated positions as independent
    // observations.
    const bool splitting = opt.holdout > 1 && distinct > 1;
    if (!splitting)
        out << "no validation split ("
            << (distinct > 1 ? "disabled" : "no game ids in the data")
            << "): the fit will run for every epoch asked for\n";

    // -- coefficients ------------------------------------------------------
    out << "extracting coefficients..." << std::flush;
    const auto started = std::chrono::steady_clock::now();

    std::vector<Entry> data(fens.size());
    {
        // One evaluation object and one copy of the weights per thread will
        // not do: the weights are global, and extraction perturbs them. So
        // extraction is single-threaded per weight vector -- and instead the
        // positions are split, with each thread restoring what it touched
        // before the next reads it. That is only safe with one thread, so
        // this loop is deliberately serial.
        //
        // It is the one slow step (minutes for a million positions) and it
        // runs once, not once per epoch.
        ClassicEval eval;
        for (std::size_t i = 0; i < fens.size(); ++i) {
            Position pos(fens[i]);
            data[i].result = results[i];

            // The blend, exactly as SPEC 8.2 writes it:
            //
            //     y = lambda * sigmoid(score / 400) + (1 - lambda) * result
            //
            // The conversion uses a plain 400, not the fitted K. K is a
            // property of *this evaluation's* scale and is fitted against
            // the targets, so using it here would define the target in terms
            // of itself.
            const bool haveScore = !std::isnan(scores[i]);
            data[i].target =
                haveScore && opt.lambda > 0.0
                    ? opt.lambda * sigmoid(1.0, scores[i]) + (1.0 - opt.lambda) * results[i]
                    : results[i];
            // A hash of the game id, so the split does not depend on the
            // order games happen to appear in.
            data[i].validation =
                splitting &&
                (games[i] * 0x9E3779B97F4A7C15ULL >> 32) % std::uint64_t(opt.holdout) == 0;
            extract(eval, pos, model, data[i]);
        }
    }

    std::uint64_t nonzero = 0;
    std::uint64_t validationCount = 0;
    for (const Entry& e : data) {
        nonzero += e.coeffs.size();
        validationCount += e.validation ? 1 : 0;
    }

    // How many positions each weight was actually seen in.
    //
    // This is the number that decides whether a weight can be fitted at all,
    // and the first run of this tuner is the argument for having it. Adam
    // normalises every parameter's step by its own gradient magnitude --
    // which is exactly what lets one learning rate serve weights of very
    // different sizes, and exactly what throws away the evidence a sparse
    // feature's small gradient carries. A weight seen in a hundred positions
    // took the same size step as one seen in a million, and after three
    // hundred epochs it had been driven wherever those hundred positions
    // pointed.
    //
    // The result looked plausible and lost 199 +/- 38 Elo. An enemy pawn on
    // our own second rank scored +191 for us, a pawn six ranks up scored
    // +166 as shelter: both terms that fire in a fraction of a percent of
    // positions, both driven to nonsense, and neither visible in a falling
    // error curve.
    //
    // So: below `--min-support` a weight is held at its hand-authored value,
    // and above it the step is scaled by the square root of the support --
    // which is to say, by the precision of the estimate rather than by
    // nothing at all.
    std::vector<std::uint64_t> support(model.theta.size(), 0);
    for (const Entry& e : data)
        for (const auto& [index, raw] : e.coeffs) ++support[index];

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started)
                             .count();
    out << " " << elapsed / 1000.0 << "s, " << double(nonzero) / double(data.size())
        << " live weights per position\n";

    std::vector<std::uint64_t> sorted;
    for (std::size_t p = 0; p < support.size(); ++p)
        if (support[p] >= std::uint64_t(opt.minSupport)) sorted.push_back(support[p]);
    std::sort(sorted.begin(), sorted.end());

    const double reference = sorted.empty() ? 1.0 : double(sorted[sorted.size() / 2]);

    std::vector<double> rate(model.theta.size(), 0.0);
    int held = 0;

    for (std::size_t p = 0; p < support.size(); ++p) {
        if (support[p] < std::uint64_t(opt.minSupport)) {
            ++held;
            continue;  // rate stays 0: the weight does not move
        }
        rate[p] = std::sqrt(std::min(1.0, double(support[p]) / reference));
    }

    out << "support: median " << std::uint64_t(reference) << ", " << held << " of "
        << model.theta.size() << " weights held below " << opt.minSupport << "\n";

    if (!sorted.empty())
        out << "         weakest fitted weight seen in " << sorted.front() << " positions ("
            << std::fixed << std::setprecision(3)
            << 100.0 * double(sorted.front()) / double(data.size()) << "%)\n";

    // -- the fit -----------------------------------------------------------
    if (splitting)
        out << "held out " << validationCount << " positions ("
            << 100.0 * double(validationCount) / double(data.size()) << "%) from 1 game in "
            << opt.holdout << "\n";

    const double k = opt.k > 0.0 ? opt.k : fit_k(data, model, opt.threads, out);

    // Adam. The scales here differ by orders of magnitude -- a passed pawn on
    // the seventh is 200 and a knight's mobility step is 6 -- and plain
    // gradient descent with one learning rate either crawls on the small ones
    // or diverges on the large.
    std::vector<double> grad(model.theta.size(), 0.0);
    std::vector<double> m(model.theta.size(), 0.0);
    std::vector<double> v(model.theta.size(), 0.0);
    const double beta1 = 0.9, beta2 = 0.999, eps = 1e-8;

    const std::vector<double> initialMeans = table_means(model);
    if (opt.prior > 0.0)
        out << "prior " << std::scientific << std::setprecision(2) << opt.prior
            << std::defaultfloat
            << ": the fit is pulled back toward the hand-authored "
               "values,\nfurthest where the data has least to say\n";
    if (opt.fixMaterial)
        out << "piece-square table means held where they started; the material each "
               "fit wanted\nis reported at the end rather than absorbed into the "
               "tables\n";

    double trainError = error(data, model, k, opt.threads, false);
    double bestValidation = splitting ? error(data, model, k, opt.threads, true) : 0.0;
    std::vector<double> bestTheta = model.theta;
    int bestEpoch = 0;

    out << "epoch    0   train " << std::setprecision(6) << trainError;
    if (splitting) out << "   holdout " << bestValidation;
    out << "\n";

    for (int epoch = 1; epoch <= opt.epochs; ++epoch) {
        gradient(data, model, k, opt.threads, opt.prior, grad);

        const double correction1 = 1.0 - std::pow(beta1, epoch);
        const double correction2 = 1.0 - std::pow(beta2, epoch);

        for (std::size_t j = 0; j < model.theta.size(); ++j) {
            m[j] = beta1 * m[j] + (1.0 - beta1) * grad[j];
            v[j] = beta2 * v[j] + (1.0 - beta2) * grad[j] * grad[j];
            model.theta[j] -=
                rate[j] * opt.lr * (m[j] / correction1) / (std::sqrt(v[j] / correction2) + eps);
        }

        if (opt.fixMaterial) recentre(model, initialMeans);

        if (epoch % 10 != 0 && epoch != opt.epochs) continue;

        trainError = error(data, model, k, opt.threads, false);
        out << "epoch " << std::setw(4) << epoch << "   train " << std::setprecision(6)
            << trainError;

        if (!splitting) {
            out << "\n";
            bestTheta = model.theta;
            bestEpoch = epoch;
            continue;
        }

        // The number that decides when to stop. The training error falls for
        // as long as there are epochs; the held-out error is the one that
        // says whether the fit has started learning the games rather than
        // the game.
        const double validation = error(data, model, k, opt.threads, true);
        out << "   holdout " << validation;

        if (validation < bestValidation) {
            bestValidation = validation;
            bestTheta = model.theta;
            bestEpoch = epoch;
        } else {
            out << "   (worse)";
        }
        out << "\n";
    }

    if (splitting && bestEpoch != opt.epochs) {
        model.theta = bestTheta;
        out << "\nkeeping epoch " << bestEpoch << ", where the held-out error was lowest"
            << " (" << std::setprecision(6) << bestValidation << ").\n"
            << "The later epochs fit the training games better and the held-out ones worse,\n"
            << "which is overfitting and not progress.\n";
    }

    // The tables hold integers, so the fit's answer is whatever it rounds to
    // -- and the error is quoted after rounding, because that is the
    // evaluation that will actually play.
    apply(model);
    for (std::size_t p = 0; p < model.theta.size(); ++p)
        model.theta[p] = std::lround(model.theta[p]);

    out << "\nrounded      train " << std::setprecision(6)
        << error(data, model, k, opt.threads, false);
    if (splitting) out << "   holdout " << error(data, model, k, opt.threads, true);
    out << "\n\n";

    if (opt.out.empty()) {
        report(out, model, initialMeans);
    } else {
        std::ofstream file(opt.out);
        if (!file) {
            out << "could not write " << opt.out << "\n";
            return 1;
        }
        report(file, model, initialMeans);
        out << "written to " << opt.out << "\n";
    }

    return 0;
}

#endif  // HORIZON_TEXEL

}  // namespace horizon::tools
