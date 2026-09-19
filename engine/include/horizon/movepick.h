// Staged move ordering.
//
// Moves are generated and scored a stage at a time, because most nodes never
// see past the first few. A node that fails high on the transposition-table
// move has not generated a single move; one that fails high on a good capture
// has never touched the quiet move generator or the history tables.
//
// Stage order, and why:
//   1. the TT move        -- already known to be good in this exact position
//   2. good captures      -- SEE >= 0, by what they win and capture history
//   3. killers            -- quiet moves that refuted a sibling at this ply
//   4. the counter-move   -- the standard reply to the opponent's last move
//   5. remaining quiets   -- by butterfly and continuation history
//   6. bad captures       -- SEE < 0, tried last because they usually lose

#ifndef HORIZON_MOVEPICK_H
#define HORIZON_MOVEPICK_H

#include "horizon/history.h"
#include "horizon/movegen.h"
#include "horizon/position.h"
#include "horizon/types.h"

namespace horizon {

// The continuation-history rows that apply at this node: one per distance
// back. A null entry means there was no move that far back, or it was a null
// move, in which case that row contributes nothing.
struct ContinuationRows {
    const PieceToHistory* rows[3] = {nullptr, nullptr, nullptr};
};

class MovePicker {
public:
    // Main search.
    MovePicker(const Position& pos, Move ttMove, const ButterflyHistory& history,
               const CaptureHistory& captureHistory, const ContinuationRows& continuation,
               const Killers& killers, Move counterMove);

    // Quiescence: captures and promotions, or every evasion while in check.
    // Quiet checks at the first quiescence ply are Tier 1 in the spec and are
    // not implemented yet; they need a QUIET_CHECKS generator.
    MovePicker(const Position& pos, Move ttMove, const ButterflyHistory& history,
               const CaptureHistory& captureHistory);

    MovePicker(const MovePicker&) = delete;
    MovePicker& operator=(const MovePicker&) = delete;

    // Move::none() when the list is exhausted. Moves are pseudo-legal; the
    // caller filters with Position::legal(), which is cheaper than doing it
    // here for moves that never get searched.
    Move next_move(bool skipQuiets = false);

    // Which stage produced the last move, for the caller's pruning decisions.
    bool last_was_quiet() const { return lastWasQuiet_; }

private:
    enum Stage {
        MAIN_TT,
        CAPTURE_INIT,
        GOOD_CAPTURE,
        KILLER_1,
        KILLER_2,
        COUNTER_MOVE,
        QUIET_INIT,
        QUIET,
        BAD_CAPTURE,

        EVASION_TT,
        EVASION_INIT,
        EVASION,

        QSEARCH_TT,
        QCAPTURE_INIT,
        QCAPTURE,

        DONE
    };

    void score_captures();
    void score_quiets();
    void score_evasions();

    // Moves the best remaining move to the front and returns it.
    Move select_best();

    const Position& pos_;
    const ButterflyHistory* history_ = nullptr;
    const CaptureHistory* captureHistory_ = nullptr;
    ContinuationRows continuation_;

    Move ttMove_;
    Killers killers_;
    Move counterMove_ = Move::none();

    Stage stage_ = DONE;
    bool lastWasQuiet_ = false;

    ExtMove moves_[MAX_MOVES];
    ExtMove* cur_ = moves_;
    ExtMove* end_ = moves_;
    ExtMove* endBadCaptures_ = moves_;
};

}  // namespace horizon

#endif  // HORIZON_MOVEPICK_H
