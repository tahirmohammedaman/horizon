#include "horizon/search.h"

#include <algorithm>
#include <cmath>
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

// Late move reduction table, in hundredths of a ply so the tuning parameters
// can be integers. Sized for the deepest search and the widest move list.
constexpr int REDUCTION_DEPTHS = int(MAX_PLY) + 1;
constexpr int REDUCTION_MOVES = int(MAX_MOVES);

int Reductions[REDUCTION_DEPTHS][REDUCTION_MOVES];

}  // namespace

template <EvalPolicy Eval>
void Search<Eval>::init_reductions() {
    for (int depth = 0; depth < REDUCTION_DEPTHS; ++depth)
        for (int moveCount = 0; moveCount < REDUCTION_MOVES; ++moveCount) {
            if (depth == 0 || moveCount == 0) {
                Reductions[depth][moveCount] = 0;
                continue;
            }

            const double r = params::lmr_base / 100.0 + std::log(double(depth)) *
                                                            std::log(double(moveCount)) /
                                                            (params::lmr_divisor / 100.0);

            Reductions[depth][moveCount] = std::max(0, int(r));
        }
}

template <EvalPolicy Eval>
int Search<Eval>::reduction(int depth, int moveCount) {
    return Reductions[std::min(depth, REDUCTION_DEPTHS - 1)]
                     [std::min(moveCount, REDUCTION_MOVES - 1)];
}

template <EvalPolicy Eval>
void Search<Eval>::clear() {
    nodes_.store(0, std::memory_order_relaxed);
    rootMoves_.clear();

    tt_.clear();
    history_.clear();
    captureHistory_.clear();
    continuation_.clear();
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

// The continuation-history rows in scope at this ply: one, two and four plies
// back. Four rather than three because the move two before the opponent's
// reply is often the one that set up the current structure, and it carries
// more information than the intervening ply does.
template <EvalPolicy Eval>
ContinuationRows Search<Eval>::continuation_rows(int ply) {
    ContinuationRows rows;
    int slot = 0;

    for (int back : {1, 2, 4}) {
        if (ply >= back) {
            const Stack& prev = stack_[ply - back];
            if (prev.currentMove.is_ok() && prev.movedPiece != NO_PIECE)
                rows.rows[slot] = &continuation_(prev.movedPiece, prev.currentMove.to_sq());
        }
        ++slot;
    }

    return rows;
}

template <EvalPolicy Eval>
void Search<Eval>::update_continuation(int ply, Piece pc, Square to, int bonus) {
    if (pc == NO_PIECE) return;

    for (int back : {1, 2, 4}) {
        if (ply < back) break;

        const Stack& prev = stack_[ply - back];
        if (prev.currentMove.is_ok() && prev.movedPiece != NO_PIECE)
            continuation_(prev.movedPiece, prev.currentMove.to_sq())(pc, to) << bonus;
    }
}

template <EvalPolicy Eval>
void Search<Eval>::update_capture_stats(const Position& pos, Move best, const Move* tried,
                                        int triedCount, int depth) {
    const int bonus = history_bonus(depth);

    auto captured_type = [&pos](Move m) {
        return m.type_of() == EN_PASSANT ? PAWN : type_of(pos.piece_on(m.to_sq()));
    };

    if (pos.capture(best))
        captureHistory_(pos.moved_piece(best), best.to_sq(), captured_type(best)) << bonus;

    for (int i = 0; i < triedCount; ++i)
        if (tried[i] != best)
            captureHistory_(pos.moved_piece(tried[i]), tried[i].to_sq(),
                            captured_type(tried[i]))
                << -bonus;
}

template <EvalPolicy Eval>
void Search<Eval>::update_quiet_stats(int ply, Move best, const Move* tried, int triedCount,
                                      int depth) {
    const Color us =
        stack_[ply].movedPiece != NO_PIECE ? color_of(stack_[ply].movedPiece) : WHITE;
    const int bonus = history_bonus(depth);

    history_(us, best) << bonus;
    update_continuation(ply, stack_[ply].movedPiece, best.to_sq(), bonus);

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
Value Search<Eval>::qsearch(Position& pos, Value alpha, Value beta, int ply, int qsPly) {
    constexpr bool PvNode = NT == PV;

    nodes_.fetch_add(1, std::memory_order_relaxed);
    check_limits();

    seldepth_ = std::max(seldepth_, ply);

    if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;
    if (pos.is_draw(ply)) return VALUE_DRAW;
    if (ply >= MAX_PLY) return eval_.evaluate(pos);

    if constexpr (PvNode) pvLength_[ply] = ply;

    const bool inCheck = bool(pos.checkers());
    const bool checks = !inCheck && qsPly < params::qsearch_check_plies;

    // Quiescence stores at two depths so that a result found while searching
    // checks or evasions is not reused at a ply that only looked at captures.
    const int ttDepth = inCheck || checks ? DEPTH_QS_CHECKS : DEPTH_QS_NO_CHECKS;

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

    MovePicker mp(pos, tte.is_hit ? tte.move : Move::none(), history_, captureHistory_, checks);

    Move bestMove = Move::none();
    int legalMoves = 0;

    for (Move m = mp.next_move(); m != Move::none(); m = mp.next_move()) {
        if (!pos.legal(m)) continue;
        ++legalMoves;

        // Delta pruning: even winning this piece outright, plus a margin for
        // whatever positional gain might follow, would not reach alpha. Not
        // for a quiet check: it wins nothing to measure, and a check that
        // mates is exactly what it is there to find when material is short.
        if (!inCheck && best > VALUE_MATED_IN_MAX_PLY && m.type_of() != PROMOTION &&
            !mp.last_was_quiet()) {
            const Value captured =
                m.type_of() == EN_PASSANT ? PawnValue : PieceValue[pos.piece_on(m.to_sq())];

            if (best + captured + params::qsearch_delta_margin <= alpha) continue;
        }

        stack_[ply].currentMove = m;
        stack_[ply].movedPiece = pos.moved_piece(m);

        if constexpr (PvNode) pvLength_[ply + 1] = ply + 1;

        eval_.on_make_move(pos, m);
        pos.do_move(m);
        const Value score = -qsearch<NT>(pos, -beta, -alpha, ply + 1, qsPly + 1);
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

    // Is the static evaluation better than it was two plies ago -- that is,
    // is this side's position trending the right way? A position that is
    // improving deserves less aggressive pruning, because the reason to
    // believe the static judgement is weaker when it keeps changing.
    const bool improving = !inCheck && rawEval != VALUE_NONE && ply >= 2 &&
                           stack_[ply - 2].staticEval != VALUE_NONE &&
                           rawEval > stack_[ply - 2].staticEval;

    // ---- pruning before the move loop ------------------------------------
    //
    // Everything here is forward pruning: the node returns without searching,
    // on the strength of a static judgement. All of it is unsound in the
    // sense that a position can always be the exception -- which is why none
    // of it runs at a PV node or while in check, and why each has a depth
    // limit past which the search is trusted over the guess.
    if (!PvNode && !inCheck && rawEval != VALUE_NONE &&
        std::abs(beta) < VALUE_MATE_IN_MAX_PLY) {
        // Reverse futility. The position is so far above beta that a whole
        // piece of slack would not bring it back down, so the opponent is
        // very unlikely to be able to either.
        if (depth <= params::rfp_max_depth &&
            rawEval - params::rfp_margin * (depth - improving) >= beta)
            return rawEval;

        // Null-move pruning. Hand the opponent a free move; if the position
        // survives that, it was too good to need searching.
        //
        // This is exactly wrong in zugzwang, where being obliged to move is
        // the whole problem -- hence the non-pawn-material requirement, which
        // excludes the pawn endings where zugzwang decides games, and the
        // verification search at high depth.
        if (depth >= params::nmp_min_depth && rawEval >= beta && ply >= nmpMinPly_ &&
            pos.non_pawn_material(pos.side_to_move()) > VALUE_ZERO &&
            (ply == 0 || stack_[ply - 1].currentMove != Move::null())) {
            const int reduction = params::nmp_base_reduction +
                                  depth / params::nmp_depth_divisor +
                                  std::min(int(rawEval - beta) / params::nmp_eval_divisor,
                                           params::nmp_max_eval_reduction);

            stack_[ply].currentMove = Move::null();
            stack_[ply].movedPiece = NO_PIECE;

            eval_.on_null_move();
            pos.do_null_move();
            Value nullScore =
                -negamax<NonPV>(pos, -beta, -beta + 1, depth - reduction, ply + 1);
            pos.undo_null_move();
            eval_.on_unmake_null();

            if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

            if (nullScore >= beta) {
                // A mate score from a null-move search is not a real mate:
                // the opponent was never allowed to defend against it.
                if (nullScore >= VALUE_MATE_IN_MAX_PLY) nullScore = beta;

                if (depth < params::nmp_verification_depth) return nullScore;

                // Deep enough to be worth checking. Re-search this position
                // at reduced depth with null moves disabled, so verification
                // cannot reach the same conclusion by the same route.
                nmpMinPly_ = ply + 3 * (depth - reduction) / 4;
                const Value verified =
                    negamax<NonPV>(pos, beta - 1, beta, depth - reduction, ply);
                nmpMinPly_ = 0;

                if (verified >= beta) return nullScore;
            }
        }
    }

    const ContinuationRows continuationRows = continuation_rows(ply);
    MovePicker mp(pos, ttMove, history_, captureHistory_, continuationRows, killers_[ply],
                  counter_move(ply));

    Move triedQuiets[MAX_TRIED_QUIETS];
    int triedQuietCount = 0;
    Move triedCaptures[MAX_TRIED_QUIETS];
    int triedCaptureCount = 0;

    Value best = -VALUE_INFINITE;
    Move bestMove = Move::none();
    int moveCount = 0;

    bool skipQuiets = false;

    for (Move m = mp.next_move(skipQuiets); m != Move::none(); m = mp.next_move(skipQuiets)) {
        if (!pos.legal(m)) continue;

        const bool isQuiet = mp.last_was_quiet();
        ++moveCount;

        const bool givesCheck = pos.gives_check(m);

        // ---- pruning inside the move loop --------------------------------
        //
        // Unlike reductions, none of this re-searches: a move pruned here is
        // never looked at again. That is why it is confined to shallow depth,
        // non-PV nodes, and positions where a mate is not already in hand.
        if (!PvNode && !inCheck && best > VALUE_MATED_IN_MAX_PLY) {
            if (isQuiet) {
                // Late move pruning. Once this many quiet moves have been
                // tried at shallow depth, stop asking the picker for more --
                // `skipQuiets` tells it not to bother generating them.
                if (depth <= params::lmp_max_depth &&
                    moveCount >= (params::lmp_base + depth * depth) / (2 - improving))
                    skipQuiets = true;

                // Futility. The static evaluation plus a depth-scaled margin
                // still does not reach alpha, so a quiet move will not either.
                if (!givesCheck && depth <= params::futility_max_depth &&
                    rawEval != VALUE_NONE && rawEval + params::futility_margin * depth <= alpha)
                    skipQuiets = true;

                if (skipQuiets) continue;

                // A quiet move that simply hangs material.
                if (depth <= params::see_quiet_max_depth &&
                    !pos.see_ge(m, -params::see_quiet_margin * depth))
                    continue;
            } else if (depth <= params::see_noisy_max_depth &&
                       !pos.see_ge(m, -params::see_noisy_margin * depth * depth)) {
                // A capture that loses material, with no depth left to find
                // the justification.
                continue;
            }
        }

        // Check extension. A forcing line is worth an extra ply -- but only
        // when the checking move is not itself losing material, or the search
        // spends its extensions on spite checks.
        const int extension = givesCheck && pos.see_ge(m, VALUE_ZERO) ? 1 : 0;
        const int newDepth = depth - 1 + extension;

        stack_[ply].currentMove = m;
        stack_[ply].movedPiece = pos.moved_piece(m);
        stack_[ply].moveCount = moveCount;

        // Clear the child's row first. A move that fails high is not searched
        // with a full window, so the child never writes one -- and update_pv
        // would otherwise splice in whatever an earlier sibling left there.
        if constexpr (PvNode) pvLength_[ply + 1] = ply + 1;

        eval_.on_make_move(pos, m);
        pos.do_move(m, givesCheck);

        // Principal variation search, with late move reductions.
        //
        // The first move gets a full window. Every other move is assumed to
        // be worse and tested with a null window, which is far cheaper -- and
        // moves late in a well-ordered list are additionally searched
        // *shallower*, on the same assumption. A move that beats either
        // assumption is re-searched properly, so the cost of being wrong is
        // one extra search and the cost of being right is most of the tree.
        Value score;
        if (moveCount == 1) {
            score = -negamax<NT>(pos, -beta, -alpha, newDepth, ply + 1);
        } else {
            int reduced = newDepth;

            if (depth >= params::lmr_min_depth && moveCount >= params::lmr_min_move_count &&
                isQuiet && !inCheck) {
                int r = reduction(depth, moveCount);

                // The principal variation is where accuracy matters most, so
                // it is reduced less.
                if constexpr (PvNode) --r;

                // A move with good history has earned the benefit of the
                // doubt; one with bad history has earned the opposite.
                int hist = history_(pos.side_to_move(), m);
                for (const PieceToHistory* row : continuationRows.rows)
                    if (row) hist += (*row)(pos.moved_piece(m), m.to_sq());

                r -= hist / params::lmr_history_divisor;

                // Never reduce into quiescence directly -- that turns a
                // reduction into a different kind of search.
                reduced = std::clamp(newDepth - r, 1, newDepth);
            }

            score = -negamax<NonPV>(pos, -(alpha + 1), -alpha, reduced, ply + 1);

            // The reduction said this move was not worth a full look, and it
            // beat alpha anyway. Take the reduction back.
            if (reduced < newDepth && score > alpha)
                score = -negamax<NonPV>(pos, -(alpha + 1), -alpha, newDepth, ply + 1);

            if (PvNode && score > alpha && score < beta)
                score = -negamax<PV>(pos, -beta, -alpha, newDepth, ply + 1);
        }

        pos.undo_move(m);
        eval_.on_unmake_move();

        if (stop_.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (isQuiet) {
            if (triedQuietCount < MAX_TRIED_QUIETS) triedQuiets[triedQuietCount++] = m;
        } else if (triedCaptureCount < MAX_TRIED_QUIETS) {
            triedCaptures[triedCaptureCount++] = m;
        }

        if (score > best) {
            best = score;

            if (score > alpha) {
                bestMove = m;
                alpha = score;

                if constexpr (PvNode) update_pv(ply, m);

                if (score >= beta) {
                    // A move that refuted the node says the moves tried
                    // before it did not, whichever kind they were.
                    if (isQuiet)
                        update_quiet_stats(ply, m, triedQuiets, triedQuietCount, depth);

                    update_capture_stats(pos, m, triedCaptures, triedCaptureCount, depth);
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
                iterationBest_ = rm.move;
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
    nmpMinPly_ = 0;

    // Rebuilt per search rather than once, so that changing the tuning
    // parameters through UCI takes effect without a restart.
    init_reductions();
    time_.init(limits, position.side_to_move(), start);
    tt_.new_search();

    for (Killers& k : killers_) k.clear();
    for (Stack& s : stack_) s = Stack{};

    Position pos(position);
    eval_.reset(pos);

    rootMoves_.clear();
    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        RootMove rm;
        rm.move = em.move;
        rootMoves_.push_back(std::move(rm));
    }

    if (rootMoves_.empty()) return Move::none();

    const int maxDepth =
        limits.depth ? std::min(limits.depth, int(MAX_PLY) - 1) : int(MAX_PLY) - 1;

    Move best = rootMoves_.front().move;
    Value previousScore = VALUE_NONE;

    for (int depth = 1; depth <= maxDepth; ++depth) {
        seldepth_ = 0;
        bestMoveChanges_ = 0;
        iterationBest_ = Move::none();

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

        auto report = [&](const RootMove& rm, Value v) {
            if (!info_) return;
            SearchInfo si;
            si.depth = depth;
            si.seldepth = std::max(seldepth_, depth);
            si.nodes = nodes_.load(std::memory_order_relaxed);
            si.elapsedMs = elapsed_ms(start);
            si.hashfull = tt_.hashfull();
            si.pv = rm.pv;

            if (std::abs(v) >= VALUE_MATE_IN_MAX_PLY) {
                si.mate = true;
                // Distance in moves, positive when we are giving mate.
                si.score = v > 0 ? (VALUE_MATE - v + 1) / 2 : -(VALUE_MATE + v) / 2;
            } else {
                si.score = v;
            }

            info_(si);
        };

        // An aborted iteration has only searched a prefix of the root moves,
        // so its ordering is not trustworthy, and by default the previous
        // depth's answer stands. But a move that raised alpha in it was
        // searched to the full depth and beat everything searched before it,
        // the previous best included (always searched first). Throwing that
        // away is what made the clock-limited search waste whole iterations:
        // at 60 s + 0.6 s, a 12 s think on move 5 ending in the previous
        // depth's move, and about 70% of moves after move 50 ending on the
        // hard limit (G23, `docs/results/studies/time-management.md`).
        if (stop_.load(std::memory_order_relaxed)) {
            if (iterationBest_ && iterationBest_ != best) {
                for (const RootMove& rm : rootMoves_) {
                    if (rm.move != iterationBest_) continue;
                    best = rm.move;
                    report(rm, rm.score);
                    break;
                }
            }
            break;
        }

        if (rootMoves_.front().move != best) ++bestMoveChanges_;
        best = rootMoves_.front().move;
        previousScore = rootMoves_.front().score;

        report(rootMoves_.front(), score);

        // A forced mate ends the search when the engine is managing its own
        // clock: the game is won, and the time is worth more later.
        //
        // But only once this iteration is deep enough to have seen the mate
        // for itself. A shallower one read it from the hash table, left there
        // by an earlier search of this game, and a hash score knows nothing
        // of the game's history: stopping at depth 1 on a claimed mate in 29
        // cannot see the repetition it is walking into. That drew 12 won games
        // in 1000 on a 10 s + 0.1 s clock (D55).
        //
        // And an explicit `go depth` or `go nodes` asked for a specific amount
        // of work, and stopping short of it hides shorter mates. The pruning
        // that makes the search fast can leave a mate in 2 sitting behind a
        // mate in 3 for several iterations -- measured at one position where
        // the mate in 3 appears at depth 5 and is not improved until depth 11.
        // Either one wins, so this is worth very little Elo; it is worth
        // having because "go depth 20" meaning twenty is the difference
        // between a search that can be reasoned about and one that cannot.
        if (std::abs(score) >= VALUE_MATE_IN_MAX_PLY && !limits_.depth && !limits_.nodes &&
            VALUE_MATE - std::abs(score) <= depth)
            break;

        if (limits_.nodes && nodes_.load(std::memory_order_relaxed) >= limits_.nodes) break;

        // Starting an iteration that cannot finish wastes the whole of it --
        // unless the answer just changed, in which case it is worth finding
        // out whether it is about to change again.
        if (time_.soft_expired(bestMoveChanges_ > 0)) break;
    }

    return best;
}

template class Search<ClassicEval>;
template class Search<nnue::NnueEval>;

std::unique_ptr<SearchDriver> make_search(EvalMode mode) {
    switch (mode) {
        case EvalMode::Nnue:
            return std::make_unique<Search<nnue::NnueEval>>();
        case EvalMode::Classic:
        default:
            return std::make_unique<Search<ClassicEval>>();
    }
}

}  // namespace horizon::search
