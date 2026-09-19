#include "horizon/search.h"

#include <algorithm>
#include <cstdlib>

#include "horizon/movegen.h"
#include "horizon/movepick.h"
#include "horizon/params.h"

namespace horizon::search {

namespace {

// How often to look at the clock. Frequent enough that a hard limit is honoured
// promptly, rare enough that the syscall does not show up in the profile.
constexpr std::uint64_t CHECK_INTERVAL = 2047;

// Quiet moves tried before the one that caused a cutoff get a matching malus,
// so the table learns what did not work as well as what did.
constexpr int MAX_TRIED_QUIETS = 64;

}  // namespace

template <EvalPolicy Eval>
void Search<Eval>::clear() {
    nodes_.store(0, std::memory_order_relaxed);
    rootMoves_.clear();

    tt_.clear();
    history_.clear();
    counterMoves_.clear();
    for (Killers& k : killers_) k.clear();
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

// The move that refuted the opponent's last move, the last time they played it.
template <EvalPolicy Eval>
Move Search<Eval>::counter_move(int ply) const {
    if (ply == 0) return Move::none();

    const Stack& prev = stack_[ply - 1];
    if (!prev.currentMove.is_ok() || prev.movedPiece == NO_PIECE) return Move::none();

    return counterMoves_(prev.movedPiece, prev.currentMove.to_sq());
}

template <EvalPolicy Eval>
void Search<Eval>::update_quiet_stats(int ply, Move best, const Move* tried, int triedCount,
                                      int depth) {
    const Color us =
        stack_[ply].movedPiece != NO_PIECE ? color_of(stack_[ply].movedPiece) : WHITE;
    const int bonus = history_bonus(depth);

    history_(us, best) << bonus;

    // Everything tried before the cutoff move failed; saying so is most of
    // what makes the table useful.
    for (int i = 0; i < triedCount; ++i)
        if (tried[i] != best) history_(us, tried[i]) << -bonus;

    killers_[ply].update(best);

    if (ply > 0) {
        const Stack& prev = stack_[ply - 1];
        if (prev.currentMove.is_ok() && prev.movedPiece != NO_PIECE)
            counterMoves_(prev.movedPiece, prev.currentMove.to_sq()) = best;
    }
}

// Captures and promotions only, until the position is quiet enough that the
// static evaluation means something. Without this, every leaf is measured in
// the middle of an exchange and the engine hangs material constantly.
template <EvalPolicy Eval>
template <typename Search<Eval>::NodeType NT>
Value Search<Eval>::qsearch(Position& pos, Value alpha, Value beta, int ply) {
    constexpr bool PvNode = NT == PV;

    nodes_.fetch_add(1, std::memory_order_relaxed);
    check_limits();

    seldepth_ = std::max(seldepth_, ply);

    if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;
    if (pos.is_draw(ply)) return VALUE_DRAW;
    if (ply >= MAX_PLY) return eval_.evaluate(pos);

    if constexpr (PvNode) pvLength_[ply] = ply;

    const bool inCheck = bool(pos.checkers());

    // Quiescence stores at two depths so that a result found while in check --
    // where every move was searched -- is not reused at a ply that only looked
    // at captures.
    const int ttDepth = inCheck ? DEPTH_QS_CHECKS : DEPTH_QS_NO_CHECKS;

    const TTData tte = tt_.probe(pos.key());
    const Value ttScore = tte.is_hit ? score_from_tt(tte.score, ply) : VALUE_NONE;

    if (!PvNode && tte.is_hit && tte.depth >= ttDepth && ttScore != VALUE_NONE &&
        (tte.bound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER)))
        return ttScore;

    // Standing pat: the side to move is not obliged to capture, so the static
    // evaluation is a lower bound. Not while in check -- there the king has to
    // deal with the check first, so every evasion must be searched.
    Value best = -VALUE_INFINITE;
    Value rawEval = VALUE_NONE;

    if (!inCheck) {
        rawEval = tte.is_hit && tte.eval != VALUE_NONE ? tte.eval : eval_.evaluate(pos);
        best = rawEval;

        // A stored score from a real search is a better estimate than the
        // static evaluation, when its bound points the right way.
        if (tte.is_hit && ttScore != VALUE_NONE &&
            (tte.bound & (ttScore > best ? BOUND_LOWER : BOUND_UPPER)))
            best = ttScore;

        if (best >= beta) {
            tt_.store(pos.key(), best, rawEval, BOUND_LOWER, DEPTH_NONE, Move::none(), ply);
            return best;
        }

        alpha = std::max(alpha, best);
    }

    stack_[ply].staticEval = rawEval;

    MovePicker mp(pos, tte.is_hit ? tte.move : Move::none(), history_);

    Move bestMove = Move::none();
    int legalMoves = 0;

    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) {
        if (!pos.legal(m)) continue;
        ++legalMoves;

        // Delta pruning: even winning this piece outright, plus a margin for
        // whatever positional gain might follow, would not reach alpha.
        if (!inCheck && best > VALUE_MATED_IN_MAX_PLY && m.type_of() != PROMOTION) {
            const Value captured =
                m.type_of() == EN_PASSANT ? PawnValue : PieceValue[pos.piece_on(m.to_sq())];

            if (best + captured + params::qsearch_delta_margin <= alpha) continue;
        }

        stack_[ply].currentMove = m;
        stack_[ply].movedPiece = pos.moved_piece(m);

        if constexpr (PvNode) pvLength_[ply + 1] = ply + 1;

        eval_.on_make_move(pos, m);
        pos.do_move(m);
        const Value score = -qsearch<NT>(pos, -beta, -alpha, ply + 1);
        pos.undo_move(m);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (score > best) {
            best = score;

            if (score > alpha) {
                bestMove = m;
                alpha = score;

                if constexpr (PvNode) update_pv(ply, m);

                if (score >= beta) break;
            }
        }
    }

    // Only reachable while in check, where the generated list is every legal
    // move -- so an empty one is mate.
    if (inCheck && legalMoves == 0) return mated_in(ply);

    tt_.store(pos.key(), best, rawEval, best >= beta ? BOUND_LOWER : BOUND_UPPER, ttDepth,
              bestMove, ply);

    return best;
}

template <EvalPolicy Eval>
template <typename Search<Eval>::NodeType NT>
Value Search<Eval>::negamax(Position& pos, Value alpha, Value beta, int depth, int ply) {
    constexpr bool PvNode = NT == PV;

    if (depth <= 0) return qsearch<NT>(pos, alpha, beta, ply);

    nodes_.fetch_add(1, std::memory_order_relaxed);
    check_limits();

    if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

    if constexpr (PvNode) {
        pvLength_[ply] = ply;
        seldepth_ = std::max(seldepth_, ply);
    }

    if (pos.is_draw(ply)) return VALUE_DRAW;
    if (ply >= MAX_PLY) return eval_.evaluate(pos);

    // Mate distance pruning. A mate already found closer to the root cannot be
    // improved on from here, so the window narrows -- which mostly stops the
    // search hunting for longer mates it will never play.
    alpha = std::max(alpha, mated_in(ply));
    beta = std::min(beta, mate_in(ply + 1));
    if (alpha >= beta) return alpha;

    const Key key = pos.key();
    const TTData tte = tt_.probe(key);
    const Value ttScore = tte.is_hit ? score_from_tt(tte.score, ply) : VALUE_NONE;
    const Move ttMove = tte.is_hit ? tte.move : Move::none();

    // A stored result from a search at least this deep, whose bound points the
    // right way, answers the question without searching. Never at a PV node:
    // the principal variation has to be a real sequence of moves, and a cutoff
    // here would leave a hole in it.
    if (!PvNode && tte.is_hit && tte.depth >= depth && ttScore != VALUE_NONE &&
        (tte.bound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER)))
        return ttScore;

    const bool inCheck = bool(pos.checkers());

    Value rawEval = VALUE_NONE;
    if (!inCheck)
        rawEval = tte.is_hit && tte.eval != VALUE_NONE ? tte.eval : eval_.evaluate(pos);
    stack_[ply].staticEval = rawEval;

    MovePicker mp(pos, ttMove, history_, killers_[ply], counter_move(ply));

    Move triedQuiets[MAX_TRIED_QUIETS];
    int triedQuietCount = 0;

    Value best = -VALUE_INFINITE;
    Move bestMove = Move::none();
    int moveCount = 0;

    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) {
        if (!pos.legal(m)) continue;

        const bool isQuiet = mp.last_was_quiet();
        ++moveCount;

        stack_[ply].currentMove = m;
        stack_[ply].movedPiece = pos.moved_piece(m);
        stack_[ply].moveCount = moveCount;

        // Clear the child's row first. A move that fails high is not searched
        // with a full window, so the child never writes one -- and update_pv
        // would otherwise splice in whatever an earlier sibling left there.
        if constexpr (PvNode) pvLength_[ply + 1] = ply + 1;

        eval_.on_make_move(pos, m);
        pos.do_move(m);

        // Principal variation search. The first move gets a full window; every
        // other move is assumed to be worse and is tested with a null window,
        // which is far cheaper. Only a move that beats that assumption is
        // searched again properly.
        Value score;
        if (moveCount == 1) {
            score = -negamax<NT>(pos, -beta, -alpha, depth - 1, ply + 1);
        } else {
            score = -negamax<NonPV>(pos, -(alpha + 1), -alpha, depth - 1, ply + 1);

            if (PvNode && score > alpha && score < beta)
                score = -negamax<PV>(pos, -beta, -alpha, depth - 1, ply + 1);
        }

        pos.undo_move(m);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (isQuiet && triedQuietCount < MAX_TRIED_QUIETS) triedQuiets[triedQuietCount++] = m;

        if (score > best) {
            best = score;

            if (score > alpha) {
                bestMove = m;
                alpha = score;

                if constexpr (PvNode) update_pv(ply, m);

                if (score >= beta) {
                    if (isQuiet)
                        update_quiet_stats(ply, m, triedQuiets, triedQuietCount, depth);
                    break;
                }
            }
        }
    }

    if (moveCount == 0) return inCheck ? mated_in(ply) : VALUE_DRAW;

    const Bound bound = best >= beta         ? BOUND_LOWER
                        : PvNode && bestMove ? BOUND_EXACT
                                             : BOUND_UPPER;

    tt_.store(key, best, rawEval, bound, depth, bestMove, ply);

    return best;
}

template <EvalPolicy Eval>
Value Search<Eval>::root_search(Position& pos, int depth, Value alpha, Value beta) {
    Value best = -VALUE_INFINITE;
    int moveCount = 0;

    pvLength_[0] = 0;
    stack_[0] = Stack{};

    for (RootMove& rm : rootMoves_) {
        ++moveCount;

        stack_[0].currentMove = rm.move;
        stack_[0].movedPiece = pos.moved_piece(rm.move);
        stack_[0].moveCount = moveCount;

        pvLength_[1] = 1;

        eval_.on_make_move(pos, rm.move);
        pos.do_move(rm.move);

        Value score;
        if (moveCount == 1) {
            score = -negamax<PV>(pos, -beta, -alpha, depth - 1, 1);
        } else {
            score = -negamax<NonPV>(pos, -(alpha + 1), -alpha, depth - 1, 1);
            if (score > alpha && score < beta)
                score = -negamax<PV>(pos, -beta, -alpha, depth - 1, 1);
        }

        pos.undo_move(rm.move);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return best;

        if (moveCount == 1 || score > alpha) {
            rm.score = score;
            update_pv(0, rm.move);
            rm.pv = pv_from(0);
        } else {
            // Searched with a null window, so all this says is "not better
            // than the best so far". Sorting must not believe the number.
            rm.score = -VALUE_INFINITE;
        }

        if (score > best) {
            best = score;

            if (score > alpha) {
                alpha = score;
                if (score >= beta) break;
            }
        }
    }

    return best;
}

template <EvalPolicy Eval>
Move Search<Eval>::search(const Position& position, const Limits& limits) {
    const TimePoint start = now();

    limits_ = limits;
    stop_.store(false, std::memory_order_relaxed);
    nodes_.store(0, std::memory_order_relaxed);
    time_.init(limits, position.side_to_move(), start);
    tt_.new_search();

    for (Killers& k : killers_) k.clear();
    for (Stack& s : stack_) s = Stack{};

    Position pos(position);
    eval_.reset(pos);

    rootMoves_.clear();
    for (const ExtMove& em : MoveList<LEGAL>(pos)) rootMoves_.push_back(RootMove{em.move});

    if (rootMoves_.empty()) return Move::none();

    const int maxDepth =
        limits.depth ? std::min(limits.depth, int(MAX_PLY) - 1) : int(MAX_PLY) - 1;

    Move best = rootMoves_.front().move;
    Value previousScore = VALUE_NONE;

    for (int depth = 1; depth <= maxDepth; ++depth) {
        seldepth_ = 0;
        bestMoveChanges_ = 0;

        for (RootMove& rm : rootMoves_) rm.previousScore = rm.score;

        // Aspiration windows. After a few iterations the score is a good
        // predictor of the next one, so searching a narrow window around it
        // prunes far more -- at the cost of a re-search when it is wrong.
        Value delta = params::aspiration_delta;
        Value alpha = -VALUE_INFINITE;
        Value beta = VALUE_INFINITE;

        if (depth >= params::aspiration_min_depth && previousScore != VALUE_NONE &&
            std::abs(previousScore) < VALUE_MATE_IN_MAX_PLY) {
            alpha = std::max(previousScore - delta, -VALUE_INFINITE);
            beta = std::min(previousScore + delta, VALUE_INFINITE);
        }

        Value score;
        while (true) {
            score = root_search(pos, depth, alpha, beta);

            if (stop_.load(std::memory_order_relaxed)) break;

            // Stable sort so that moves the null window said nothing about
            // keep the order the previous iteration gave them.
            std::stable_sort(
                rootMoves_.begin(), rootMoves_.end(),
                [](const RootMove& a, const RootMove& b) { return a.score > b.score; });

            if (score <= alpha) {
                // Failed low: the true score is worse than we guessed. Lower
                // the floor, and lower the ceiling too, or the re-search is
                // effectively unwindowed.
                beta = (alpha + beta) / 2;
                alpha = std::max(score - delta, -VALUE_INFINITE);
            } else if (score >= beta) {
                beta = std::min(score + delta, VALUE_INFINITE);
            } else {
                break;
            }

            delta += delta / 3;
        }

        // An aborted iteration has only searched a prefix of the root moves,
        // so its ordering is not trustworthy. Keep the previous depth's answer.
        if (stop_.load(std::memory_order_relaxed)) break;

        if (rootMoves_.front().move != best) ++bestMoveChanges_;
        best = rootMoves_.front().move;
        previousScore = rootMoves_.front().score;

        if (info_) {
            SearchInfo si;
            si.depth = depth;
            si.seldepth = std::max(seldepth_, depth);
            si.nodes = nodes_.load(std::memory_order_relaxed);
            si.elapsedMs = elapsed_ms(start);
            si.hashfull = tt_.hashfull();
            si.pv = rootMoves_.front().pv;

            if (std::abs(score) >= VALUE_MATE_IN_MAX_PLY) {
                si.mate = true;
                // Distance in moves, positive when we are giving mate.
                si.score = score > 0 ? (VALUE_MATE - score + 1) / 2 : -(VALUE_MATE + score) / 2;
            } else {
                si.score = score;
            }

            info_(si);
        }

        // A forced mate is not going to be improved on by searching deeper.
        if (std::abs(score) >= VALUE_MATE_IN_MAX_PLY) break;

        if (limits_.nodes && nodes_.load(std::memory_order_relaxed) >= limits_.nodes) break;

        // Starting an iteration that cannot finish wastes the whole of it --
        // unless the answer just changed, in which case it is worth finding
        // out whether it is about to change again.
        if (time_.soft_expired(bestMoveChanges_ > 0)) break;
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
