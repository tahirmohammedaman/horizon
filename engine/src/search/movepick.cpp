#include "horizon/movepick.h"

#include <algorithm>

#include "horizon/params.h"

namespace horizon {

namespace {

// Ordering scores live in disjoint bands so that the sort within a stage never
// lets a move escape its stage's position in the overall order.
constexpr int PROMOTION_BONUS = 1 << 20;

}  // namespace

MovePicker::MovePicker(const Position& pos, Move ttMove, const ButterflyHistory& history,
                       const CaptureHistory& captureHistory,
                       const ContinuationRows& continuation, const Killers& killers,
                       Move counterMove)
    : pos_(pos),
      history_(&history),
      captureHistory_(&captureHistory),
      continuation_(continuation),
      ttMove_(ttMove),
      killers_(killers) {
    // A killer or counter-move that is also the TT move would be tried twice.
    if (killers_.first == ttMove) killers_.first = Move::none();
    if (killers_.second == ttMove) killers_.second = Move::none();
    if (counterMove != ttMove && !killers_.contains(counterMove)) counterMove_ = counterMove;

    const bool ttUsable = ttMove && pos.pseudo_legal(ttMove);

    stage_ = pos.checkers() ? (ttUsable ? EVASION_TT : EVASION_INIT)
                            : (ttUsable ? MAIN_TT : CAPTURE_INIT);

    if (!ttUsable) ttMove_ = Move::none();
}

MovePicker::MovePicker(const Position& pos, Move ttMove, const ButterflyHistory& history,
                       const CaptureHistory& captureHistory, bool checks)
    : pos_(pos),
      history_(&history),
      captureHistory_(&captureHistory),
      ttMove_(ttMove),
      checks_(checks && !pos.checkers()) {
    // In quiescence the TT move is only worth following if it is the kind of
    // move this search would have generated anyway.
    const bool ttUsable =
        ttMove && pos.pseudo_legal(ttMove) && (pos.checkers() || pos.capture_stage(ttMove));

    stage_ = pos.checkers() ? (ttUsable ? EVASION_TT : EVASION_INIT)
                            : (ttUsable ? QSEARCH_TT : QCAPTURE_INIT);

    if (!ttUsable) ttMove_ = Move::none();
}

void MovePicker::score_captures() {
    for (ExtMove* p = cur_; p != end_; ++p) {
        const Move m = p->move;

        const PieceType victim =
            m.type_of() == EN_PASSANT ? PAWN : type_of(pos_.piece_on(m.to_sq()));
        const PieceType attacker = type_of(pos_.moved_piece(m));

        // Most valuable victim first, cheapest attacker breaking ties, and
        // then how well this particular capture has worked before -- which is
        // what distinguishes two exchanges of identical nominal value.
        p->value = 1024 * int(victim) - 16 * int(attacker) +
                   (*captureHistory_)(pos_.moved_piece(m), m.to_sq(), victim) / 8;

        if (m.type_of() == PROMOTION) p->value += PROMOTION_BONUS + int(m.promotion_type());
    }
}

void MovePicker::score_quiets() {
    const Color us = pos_.side_to_move();

    for (ExtMove* p = cur_; p != end_; ++p) {
        const Move m = p->move;
        const Piece pc = pos_.moved_piece(m);
        const Square to = m.to_sq();

        int score = (*history_)(us, m);

        // Continuation history asks "is this move good *after this sequence*",
        // which is a far sharper question than the butterfly table's "is this
        // move usually good", and it dominates the total when it has a view.
        for (const PieceToHistory* row : continuation_.rows)
            if (row) score += (*row)(pc, to);

        p->value = score;
    }
}

void MovePicker::score_evasions() {
    const Color us = pos_.side_to_move();

    for (ExtMove* p = cur_; p != end_; ++p) {
        const Move m = p->move;

        // Captures before quiet evasions, and among quiet evasions, whatever
        // history liked. The offset keeps the two groups from interleaving.
        if (pos_.capture(m)) {
            p->value = (1 << 28) + 64 * int(type_of(pos_.piece_on(m.to_sq()))) -
                       int(type_of(pos_.moved_piece(m)));
        } else {
            p->value = (*history_)(us, m);
            for (const PieceToHistory* row : continuation_.rows)
                if (row) p->value += (*row)(pos_.moved_piece(m), m.to_sq());
        }
    }
}

Move MovePicker::select_best() {
    std::swap(*cur_, *std::max_element(cur_, end_));
    return (cur_++)->move;
}

Move MovePicker::next_move(bool skipQuiets) {
    lastWasQuiet_ = false;

    while (true) {
        switch (stage_) {
            case MAIN_TT:
            case EVASION_TT:
            case QSEARCH_TT:
                stage_ = Stage(stage_ + 1);
                return ttMove_;

            case CAPTURE_INIT:
            case QCAPTURE_INIT:
                cur_ = endBadCaptures_ = moves_;
                end_ = generate<CAPTURES>(pos_, cur_);
                score_captures();
                stage_ = Stage(stage_ + 1);
                continue;

            case GOOD_CAPTURE:
                while (cur_ < end_) {
                    const Move m = select_best();
                    if (m == ttMove_) continue;

                    // Captures that lose material are not skipped, only
                    // deferred: they are occasionally the only move that
                    // works, and finding that out after the quiets is free.
                    if (pos_.see_ge(m, VALUE_ZERO)) return m;

                    *endBadCaptures_++ = ExtMove(m);
                }
                stage_ = KILLER_1;
                continue;

            case KILLER_1:
            case KILLER_2: {
                const Move killer = stage_ == KILLER_1 ? killers_.first : killers_.second;
                stage_ = Stage(stage_ + 1);

                if (!skipQuiets && killer && killer != ttMove_ && !pos_.capture(killer) &&
                    pos_.pseudo_legal(killer)) {
                    lastWasQuiet_ = true;
                    return killer;
                }
                continue;
            }

            case COUNTER_MOVE:
                stage_ = QUIET_INIT;

                if (!skipQuiets && counterMove_ && !pos_.capture(counterMove_) &&
                    pos_.pseudo_legal(counterMove_)) {
                    lastWasQuiet_ = true;
                    return counterMove_;
                }
                continue;

            case QUIET_INIT:
                // The bad captures collected above sit at the front of the
                // buffer, so the quiets are generated after them.
                cur_ = endBadCaptures_;
                end_ = generate<QUIETS>(pos_, cur_);
                score_quiets();
                stage_ = QUIET;
                continue;

            case QUIET:
                while (!skipQuiets && cur_ < end_) {
                    const Move m = select_best();
                    if (m == ttMove_ || killers_.contains(m) || m == counterMove_) continue;

                    lastWasQuiet_ = true;
                    return m;
                }

                // Rewind to the bad captures that were set aside earlier.
                cur_ = moves_;
                end_ = endBadCaptures_;
                stage_ = BAD_CAPTURE;
                continue;

            case BAD_CAPTURE:
                while (cur_ < end_) {
                    const Move m = (cur_++)->move;
                    if (m != ttMove_) return m;
                }
                stage_ = DONE;
                continue;

            case EVASION_INIT:
                cur_ = moves_;
                end_ = generate<EVASIONS>(pos_, cur_);
                score_evasions();
                stage_ = EVASION;
                continue;

            case EVASION:
                while (cur_ < end_) {
                    const Move m = select_best();
                    if (m == ttMove_) continue;

                    lastWasQuiet_ = !pos_.capture(m);
                    return m;
                }
                stage_ = DONE;
                continue;

            case QCAPTURE:
                while (cur_ < end_) {
                    const Move m = select_best();
                    if (m == ttMove_) continue;

                    // Quiescence has no depth to spend on captures that lose
                    // material outright; they are dropped rather than deferred.
                    if (!pos_.see_ge(m, VALUE_ZERO)) continue;

                    return m;
                }
                stage_ = checks_ ? QCHECK_INIT : DONE;
                continue;

            case QCHECK_INIT:
                cur_ = moves_;
                end_ = generate<QUIET_CHECKS>(pos_, cur_);
                stage_ = QCHECK;
                continue;

            // Unordered: there are rarely more than a handful, and the node
            // usually either stands pat or finds its answer among captures.
            // A check that hangs the checking piece is dropped for the same
            // reason a losing capture is.
            case QCHECK:
                while (cur_ < end_) {
                    const Move m = (cur_++)->move;
                    if (m == ttMove_ || !pos_.see_ge(m, VALUE_ZERO)) continue;
                    lastWasQuiet_ = true;
                    return m;
                }
                stage_ = DONE;
                continue;

            case DONE:
                return Move::none();
        }
    }
}

}  // namespace horizon
