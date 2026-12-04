// Search.
//
// Tier 1: iterative deepening with aspiration windows, principal variation
// search over a fail-soft alpha-beta, a transposition table, quiescence with
// stand-pat and SEE pruning, staged move ordering, and soft/hard time limits
// that stretch when the best move keeps changing.
//
// Not here yet, by design: null-move pruning, late move reductions, futility
// and late-move pruning, check extensions and continuation history are Tier 2
// (M5), and each is supposed to arrive with an SPRT result attached.
//
// The eval is a template parameter (see eval.h). SearchDriver exists so the
// UCI layer can hold one without knowing which evaluation it wraps; that costs
// one indirect call per `go`, rather than one per node.

#ifndef HORIZON_SEARCH_H
#define HORIZON_SEARCH_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "horizon/eval.h"
#include "horizon/history.h"
#include "horizon/movegen.h"
#include "horizon/movepick.h"
#include "horizon/nnue.h"
#include "horizon/position.h"
#include "horizon/timeman.h"
#include "horizon/tt.h"
#include "horizon/types.h"

namespace horizon::search {

struct Limits {
    std::int64_t time[COLOR_NB] = {0, 0};  // milliseconds left on the clock
    std::int64_t inc[COLOR_NB] = {0, 0};
    std::int64_t movetime = 0;
    int movestogo = 0;
    int depth = 0;
    std::uint64_t nodes = 0;
    bool infinite = false;

    bool use_time_management() const { return time[WHITE] || time[BLACK] || movetime; }
};

// One `info` line's worth of state. Handed to a callback rather than printed,
// so the search has no opinion about the UCI protocol and the test suite can
// read it without parsing text.
struct SearchInfo {
    int depth = 0;
    int seldepth = 0;
    Value score = VALUE_ZERO;
    bool mate = false;  // `score` is then a distance in moves, signed
    std::uint64_t nodes = 0;
    std::int64_t elapsedMs = 0;
    int hashfull = 0;
    std::vector<Move> pv;
};

using InfoHandler = std::function<void(const SearchInfo&)>;

class SearchDriver {
public:
    virtual ~SearchDriver() = default;

    // Runs to completion on the calling thread. `stop()` is the only thing
    // another thread may call while it is running.
    virtual Move search(const Position& pos, const Limits& limits) = 0;
    virtual void stop() = 0;

    virtual void clear() = 0;
    virtual void set_hash_size(std::size_t mb) = 0;
    virtual Value evaluate(const Position& pos) = 0;
    virtual std::uint64_t nodes() const = 0;

    void set_info_handler(InfoHandler h) { info_ = std::move(h); }

protected:
    InfoHandler info_;
};

template <EvalPolicy Eval>
class Search final : public SearchDriver {
public:
    Move search(const Position& pos, const Limits& limits) override;
    void stop() override { stop_.store(true, std::memory_order_relaxed); }

    void clear() override;
    void set_hash_size(std::size_t mb) override { tt_.resize(mb); }
    Value evaluate(const Position& pos) override;
    std::uint64_t nodes() const override { return nodes_.load(std::memory_order_relaxed); }

private:
    enum NodeType { PV, NonPV };

    struct RootMove {
        Move move;
        Value score = -VALUE_INFINITE;
        Value previousScore = -VALUE_INFINITE;
        std::vector<Move> pv;
    };

    // Per-ply search state. Kept in one array rather than on the C++ stack so
    // that a node can look at its parent -- which is what the counter-move
    // table needs, and what continuation history will need in M5.
    struct Stack {
        Move currentMove = Move::none();
        Piece movedPiece = NO_PIECE;
        Value staticEval = VALUE_NONE;
        int moveCount = 0;
    };

    template <NodeType NT>
    Value negamax(Position& pos, Value alpha, Value beta, int depth, int ply);

    // `qsPly` counts quiescence plies from where the main search handed over,
    // so the first one can search quiet checks.
    template <NodeType NT>
    Value qsearch(Position& pos, Value alpha, Value beta, int ply, int qsPly = 0);

    // One aspiration-windowed iteration over the root move list.
    Value root_search(Position& pos, int depth, Value alpha, Value beta);

    // Sets stop_ once the hard time limit or the node cap is reached. Checked
    // on a node-count schedule so the clock call does not dominate.
    void check_limits();

    void update_pv(int ply, Move m);
    std::vector<Move> pv_from(int ply) const;

    Move counter_move(int ply) const;
    ContinuationRows continuation_rows(int ply);

    // Reduction table, indexed [depth][moveCount]. Precomputed because the
    // logarithms would otherwise be evaluated on every move of every node.
    static void init_reductions();
    static int reduction(int depth, int moveCount);
    void update_quiet_stats(int ply, Move best, const Move* tried, int triedCount, int depth);
    void update_capture_stats(const Position& pos, Move best, const Move* tried, int triedCount,
                              int depth);
    void update_continuation(int ply, Piece pc, Square to, int bonus);

    Eval eval_;
    TimeManager time_;
    Limits limits_;

    TranspositionTable tt_;
    ButterflyHistory history_;
    CaptureHistory captureHistory_;
    ContinuationHistory continuation_;
    CounterMoveHistory counterMoves_;
    Killers killers_[MAX_PLY + 2];
    Stack stack_[MAX_PLY + 4];

    std::atomic<bool> stop_{false};
    std::atomic<std::uint64_t> nodes_{0};
    int seldepth_ = 0;

    // How many of this iteration's root moves differed from the last one.
    // Time management stretches the soft limit when the answer keeps moving.
    int bestMoveChanges_ = 0;

    // The last root move this iteration proved better than the window's
    // floor (it raised alpha at the root). When the clock aborts an
    // iteration, the root sort is not to be trusted but this move's score
    // is, so the search plays it rather than throw the iteration away (G23).
    Move iterationBest_ = Move::none();

    // Null-move pruning is disabled below this ply while a verification
    // search is running, so the verification cannot simply null-move its way
    // to the same wrong answer.
    int nmpMinPly_ = 0;

    // Triangular PV table: row `ply` holds the principal variation found from
    // that ply onwards.
    Move pvTable_[MAX_PLY + 1][MAX_PLY + 1] = {};
    int pvLength_[MAX_PLY + 1] = {};

    std::vector<RootMove> rootMoves_;
};

extern template class Search<ClassicEval>;
extern template class Search<nnue::NnueEval>;

// The evaluation the engine plays with, chosen by the EvalMode UCI option
// (D4). The search is instantiated once per evaluation (D3), so this is the
// only place the choice is made.
enum class EvalMode { Classic, Nnue };

std::unique_ptr<SearchDriver> make_search(EvalMode mode);

}  // namespace horizon::search

#endif  // HORIZON_SEARCH_H
