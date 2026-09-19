#include "horizon/search.h"

#include <algorithm>
#include <cstdlib>

#include "horizon/movegen.h"
#include "horizon/params.h"

namespace horizon::search {

namespace {

// How often to look at the clock. Frequent enough that a hard limit is honoured
// promptly, rare enough that the syscall does not show up in the profile.
constexpr std::uint64_t CHECK_INTERVAL = 2047;

// Most Valuable Victim, Least Valuable Aggressor. Crude, and still most of
// what capture ordering is worth -- a real staged picker with SEE and history
// arrives in M4.
int mvv_lva(const Position& pos, Move m) {
    const PieceType victim =
        m.type_of() == EN_PASSANT ? PAWN : type_of(pos.piece_on(m.to_sq()));
    const PieceType attacker = type_of(pos.moved_piece(m));

    return 16 * int(victim) - int(attacker);
}

void score_moves(const Position& pos, ExtMove* begin, ExtMove* end) {
    for (ExtMove* p = begin; p != end; ++p) {
        const Move m = p->move;

        if (m.type_of() == PROMOTION)
            p->value = 30000 + PieceValue[m.promotion_type()];
        else if (pos.capture(m))
            p->value = 20000 + mvv_lva(pos, m);
        else
            p->value = 0;
    }
}

// Selection sort, one move at a time. A full sort would order moves the search
// never looks at, and a beta cutoff on the first move is the common case.
void pick_best(ExtMove* begin, ExtMove* end) {
    std::swap(*begin, *std::max_element(begin, end));
}

}  // namespace

template <EvalPolicy Eval>
void Search<Eval>::clear() {
    nodes_.store(0, std::memory_order_relaxed);
    rootMoves_.clear();
}

template <EvalPolicy Eval>
Value Search<Eval>::evaluate(const Position& pos) {
    eval_.reset(pos);
    return eval_.evaluate(pos);
}

template <EvalPolicy Eval>
void Search<Eval>::check_limits() {
    if (stop_.load(std::memory_order_relaxed)) return;

    const std::uint64_t n = nodes_.load(std::memory_order_relaxed);
    if (n & CHECK_INTERVAL) return;

    if (limits_.nodes && n >= limits_.nodes) stop_.store(true, std::memory_order_relaxed);
    if (time_.hard_expired()) stop_.store(true, std::memory_order_relaxed);
}

template <EvalPolicy Eval>
void Search<Eval>::update_pv(int ply, Move m) {
    pvTable_[ply][ply] = m;
    for (int i = ply + 1; i < pvLength_[ply + 1]; ++i) pvTable_[ply][i] = pvTable_[ply + 1][i];
    pvLength_[ply] = pvLength_[ply + 1];
}

template <EvalPolicy Eval>
std::vector<Move> Search<Eval>::pv_from(int ply) const {
    std::vector<Move> pv;
    for (int i = ply; i < pvLength_[ply]; ++i) pv.push_back(pvTable_[ply][i]);
    return pv;
}

// Captures and promotions only, until the position is quiet enough that the
// static evaluation means something. Without this, every leaf is measured in
// the middle of an exchange and the engine hangs material constantly.
template <EvalPolicy Eval>
Value Search<Eval>::qsearch(Position& pos, Value alpha, Value beta, int ply) {
    nodes_.fetch_add(1, std::memory_order_relaxed);
    check_limits();

    seldepth_ = std::max(seldepth_, ply);

    if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;
    if (pos.is_draw(ply)) return VALUE_DRAW;
    if (ply >= MAX_PLY) return eval_.evaluate(pos);

    const bool inCheck = bool(pos.checkers());

    // Standing pat: the side to move is not obliged to capture, so the static
    // evaluation is a lower bound. Not while in check -- there the king has to
    // deal with the check first, so every evasion must be searched.
    Value best = -VALUE_INFINITE;
    if (!inCheck) {
        best = eval_.evaluate(pos);
        if (best >= beta) return best;
        alpha = std::max(alpha, best);
    }

    ExtMove buf[MAX_MOVES];
    ExtMove* const end = inCheck ? generate<EVASIONS>(pos, buf) : generate<CAPTURES>(pos, buf);
    score_moves(pos, buf, end);

    int legalMoves = 0;
    for (ExtMove* p = buf; p != end; ++p) {
        pick_best(p, end);
        const Move m = p->move;

        if (!pos.legal(m)) continue;
        ++legalMoves;

        // Delta pruning: even winning this piece outright, plus a margin for
        // whatever positional gain might follow, would not reach alpha.
        if (!inCheck && best > VALUE_MATED_IN_MAX_PLY && m.type_of() != PROMOTION) {
            const Value captured =
                m.type_of() == EN_PASSANT ? PawnValue : PieceValue[pos.piece_on(m.to_sq())];
            if (best + captured + params::qsearch_delta_margin <= alpha) continue;
        }

        eval_.on_make_move(pos, m);
        pos.do_move(m);
        const Value score = -qsearch(pos, -beta, -alpha, ply + 1);
        pos.undo_move(m);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (score > best) {
            best = score;
            if (score > alpha) {
                alpha = score;
                if (score >= beta) break;
            }
        }
    }

    // Only reachable while in check, where the generated list is every legal
    // move -- so an empty one is mate.
    if (inCheck && legalMoves == 0) return mated_in(ply);

    return best;
}

template <EvalPolicy Eval>
Value Search<Eval>::negamax(Position& pos, Value alpha, Value beta, int depth, int ply) {
    pvLength_[ply] = ply;

    if (depth <= 0) return qsearch(pos, alpha, beta, ply);

    nodes_.fetch_add(1, std::memory_order_relaxed);
    check_limits();

    if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

    const bool isRoot = ply == 0;

    if (!isRoot) {
        if (pos.is_draw(ply)) return VALUE_DRAW;
        if (ply >= MAX_PLY) return eval_.evaluate(pos);

        // Mate distance pruning. A mate already found closer to the root
        // cannot be improved on from here, so the window can be narrowed --
        // which mostly stops the search hunting for longer mates.
        alpha = std::max(alpha, mated_in(ply));
        beta = std::min(beta, mate_in(ply + 1));
        if (alpha >= beta) return alpha;
    }

    ExtMove buf[MAX_MOVES];
    ExtMove* const end =
        pos.checkers() ? generate<EVASIONS>(pos, buf) : generate<NON_EVASIONS>(pos, buf);
    score_moves(pos, buf, end);

    Value best = -VALUE_INFINITE;
    Move bestMove = Move::none();
    int legalMoves = 0;

    for (ExtMove* p = buf; p != end; ++p) {
        pick_best(p, end);
        const Move m = p->move;

        if (!pos.legal(m)) continue;
        ++legalMoves;

        eval_.on_make_move(pos, m);
        pos.do_move(m);
        const Value score = -negamax(pos, -beta, -alpha, depth - 1, ply + 1);
        pos.undo_move(m);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (score > best) {
            best = score;
            bestMove = m;

            if (score > alpha) {
                alpha = score;
                update_pv(ply, m);

                if (score >= beta) break;  // fail-soft: return `best`, not beta
            }
        }
    }

    if (legalMoves == 0) return pos.checkers() ? mated_in(ply) : VALUE_DRAW;

    (void)bestMove;  // becomes the transposition-table entry in M4
    return best;
}

template <EvalPolicy Eval>
Move Search<Eval>::search(const Position& position, const Limits& limits) {
    const TimePoint start = now();

    limits_ = limits;
    stop_.store(false, std::memory_order_relaxed);
    nodes_.store(0, std::memory_order_relaxed);
    time_.init(limits, position.side_to_move(), start);

    Position pos(position);
    eval_.reset(pos);

    rootMoves_.clear();
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        rootMoves_.push_back({em.move, -VALUE_INFINITE, {}});

    if (rootMoves_.empty()) return Move::none();

    const int maxDepth =
        limits.depth ? std::min(limits.depth, int(MAX_PLY) - 1) : int(MAX_PLY) - 1;
    Move best = rootMoves_.front().move;

    for (int depth = 1; depth <= maxDepth; ++depth) {
        seldepth_ = 0;

        Value alpha = -VALUE_INFINITE;
        const Value beta = VALUE_INFINITE;
        Value bestScore = -VALUE_INFINITE;
        Move bestThisIteration = Move::none();

        pvLength_[0] = 0;

        for (RootMove& rm : rootMoves_) {
            eval_.on_make_move(pos, rm.move);
            pos.do_move(rm.move);
            const Value score = -negamax(pos, -beta, -alpha, depth - 1, 1);
            pos.undo_move(rm.move);
            eval_.on_unmake_move();

            if (stop_.load(std::memory_order_relaxed)) break;

            rm.score = score;

            if (score > bestScore) {
                bestScore = score;
                bestThisIteration = rm.move;

                alpha = std::max(alpha, score);

                update_pv(0, rm.move);
                rm.pv = pv_from(0);
            }
        }

        // An aborted iteration has only searched a prefix of the root moves,
        // so its ordering is not trustworthy. Keep the previous depth's answer.
        if (stop_.load(std::memory_order_relaxed)) break;

        best = bestThisIteration;

        // Best move first at the next depth. Stable, so the rest keeps the
        // order the previous iteration gave it.
        std::stable_sort(
            rootMoves_.begin(), rootMoves_.end(),
            [](const RootMove& a, const RootMove& b) { return a.score > b.score; });

        if (info_) {
            SearchInfo si;
            si.depth = depth;
            si.seldepth = std::max(seldepth_, depth);
            si.nodes = nodes_.load(std::memory_order_relaxed);
            si.elapsedMs = elapsed_ms(start);
            si.pv = rootMoves_.front().pv;

            if (std::abs(bestScore) >= VALUE_MATE_IN_MAX_PLY) {
                si.mate = true;
                // Distance in moves, positive when we are giving mate.
                si.score = bestScore > 0 ? (VALUE_MATE - bestScore + 1) / 2
                                         : -(VALUE_MATE + bestScore) / 2;
            } else {
                si.score = bestScore;
            }

            info_(si);
        }

        // A forced mate is not going to be improved on by searching deeper.
        if (std::abs(bestScore) >= VALUE_MATE_IN_MAX_PLY) break;

        // Starting an iteration that cannot finish wastes the whole of it.
        if (time_.soft_expired()) break;
        if (limits_.nodes && nodes_.load(std::memory_order_relaxed) >= limits_.nodes) break;
    }

    return best;
}

template class Search<ClassicEval>;

std::unique_ptr<SearchDriver> make_search(EvalMode mode) {
    switch (mode) {
        case EvalMode::Classic:
        default:
            return std::make_unique<Search<ClassicEval>>();
    }
}

}  // namespace horizon::search
