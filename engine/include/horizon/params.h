// Every tunable constant in the search, in one place.
//
// A parameter declared with HORIZON_PARAM is an ordinary compile-time constant
// in a normal build, and a mutable global registered as a UCI spin option when
// HORIZON_TUNE is defined. That is what lets the SPSA tuner walk the search's
// constants without a recompile per experiment, and it is why no search file
// is allowed to contain a bare magic number.
//
// The cost of doing this from the start is a macro; the cost of retrofitting
// it across a mature search is a week.

#ifndef HORIZON_PARAMS_H
#define HORIZON_PARAMS_H

#include <string>
#include <vector>

namespace horizon::params {

struct Tunable {
    std::string name;
    int* value;
    int min;
    int max;
};

// Empty unless HORIZON_TUNE is defined.
std::vector<Tunable>& registry();

// Returns false when no parameter of that name exists.
bool set(const std::string& name, int value);

#ifdef HORIZON_TUNE

struct Registrar {
    Registrar(const char* name, int* value, int min, int max);
};

#define HORIZON_PARAM(name, def, lo, hi) \
    inline int name = (def);             \
    inline const ::horizon::params::Registrar name##_registration_(#name, &name, (lo), (hi))

#else

#define HORIZON_PARAM(name, def, lo, hi) inline constexpr int name = (def)

#endif

// ---------------------------------------------------------------------------
// Search parameters
//
// Ranges are the bounds SPSA is allowed to explore, not hard limits on what is
// sensible. Keep them wide enough to be interesting and narrow enough that a
// perturbation cannot make the search unsound.
// ---------------------------------------------------------------------------

// Bonus for having the move at all. Small, but it is the difference between
// an evaluation that understands tempo and one that does not.
HORIZON_PARAM(tempo, 20, 0, 60);

// Quiescence search refuses a capture that cannot plausibly reach alpha even
// after allowing for this much positional slack.
HORIZON_PARAM(qsearch_delta_margin, 200, 0, 800);

// Quiet moves that give check are searched at this many quiescence plies from
// where the main search handed over; 0 turns it off. Captures alone cannot
// see a quiet mating move one ply past the horizon, and one ply of checks is
// the usual cure. A structural switch rather than a weight: SPSA should be
// run with it excluded.
HORIZON_PARAM(qsearch_check_plies, 1, 0, 2);

// Aspiration windows. Too narrow and every iteration pays for a re-search;
// too wide and the window stops pruning anything. The first few iterations are
// too cheap and too volatile to be worth windowing at all.
HORIZON_PARAM(aspiration_delta, 25, 5, 200);
HORIZON_PARAM(aspiration_min_depth, 4, 2, 10);

// The soft time limit is stretched by this percentage when the best move
// changed during the last iteration -- an unstable answer is worth more time
// than a settled one.
HORIZON_PARAM(instability_extension_pct, 40, 0, 150);

// The clock (timeman.cpp). With no `movestogo`, the game is assumed to have
// this many moves left; `movestogo` itself is capped at the max. The soft
// limit is the clock over that, plus this share of the increment; the hard
// limit, which aborts an iteration, is the clock over the divisor. The
// overhead is kept back for process scheduling and the pipe to the GUI.
// Constants until G23, same values.
HORIZON_PARAM(time_moves_to_go, 30, 10, 60);
HORIZON_PARAM(time_moves_to_go_max, 40, 10, 100);
HORIZON_PARAM(time_inc_pct, 75, 0, 100);
HORIZON_PARAM(time_hard_divisor, 4, 2, 10);
HORIZON_PARAM(time_overhead_ms, 20, 0, 500);
HORIZON_PARAM(time_movetime_reserve_ms, 10, 0, 100);

// ---------------------------------------------------------------------------
// Tier 2 pruning
//
// Every technique below can be switched off through its own parameter: set a
// `*_max_depth` to 0, or a `*_min_depth` above any depth the search will
// reach. That is deliberate. Measuring what a single heuristic is worth then
// needs one binary and a UCI option rather than a build per experiment, which
// is the difference between measuring each of them and measuring the pile.
// ---------------------------------------------------------------------------

// Reverse futility, also called the static null move. If the position is
// already so far above beta that giving away a piece would not bring it back
// down, searching is unlikely to change the answer. The margin scales with
// depth because a deeper search has more chances to overturn a static
// judgement.
HORIZON_PARAM(rfp_max_depth, 8, 0, 64);
HORIZON_PARAM(rfp_margin, 80, 20, 300);

// Null-move pruning: give the opponent a free move, and if the position is
// still above beta, it was good enough to prune. Fails exactly where zugzwang
// lives, which is why it is disabled without non-pawn material and verified
// at high depth.
HORIZON_PARAM(nmp_min_depth, 3, 2, 64);
HORIZON_PARAM(nmp_base_reduction, 3, 1, 6);
HORIZON_PARAM(nmp_depth_divisor, 4, 2, 12);
HORIZON_PARAM(nmp_eval_divisor, 200, 50, 600);
HORIZON_PARAM(nmp_max_eval_reduction, 3, 0, 6);
HORIZON_PARAM(nmp_verification_depth, 12, 6, 30);

// Late move reductions. Move ordering is good enough that a move tried
// twentieth is almost certainly worse than the first, so it is searched
// shallower -- and re-searched at full depth only if it turns out not to be.
// The reduction grows with the log of both depth and move number, which is
// the shape everyone converges on because the confidence that a move is bad
// grows the same way.
HORIZON_PARAM(lmr_min_depth, 3, 2, 64);
HORIZON_PARAM(lmr_min_move_count, 3, 1, 8);
HORIZON_PARAM(lmr_base, 75, 0, 200);        // hundredths
HORIZON_PARAM(lmr_divisor, 225, 100, 500);  // hundredths
HORIZON_PARAM(lmr_history_divisor, 4000, 500, 16000);

// Late move pruning: past a certain number of quiet moves at shallow depth,
// the rest of the list is almost certainly not the answer. Unlike reductions
// this does not re-search, so it is strictly a gamble on move ordering -- and
// the count grows quadratically with depth because the gamble gets worse the
// more the node matters.
HORIZON_PARAM(lmp_max_depth, 8, 0, 64);
HORIZON_PARAM(lmp_base, 3, 1, 10);

// Futility: a quiet move that cannot lift a static evaluation to alpha, even
// with a generous margin, is not going to be the move that does.
HORIZON_PARAM(futility_max_depth, 8, 0, 64);
HORIZON_PARAM(futility_margin, 110, 40, 300);

// SEE pruning in the main search. Quiet moves that hang material and captures
// that lose it are skipped at shallow depth. The capture threshold scales
// with depth squared because a deeper search is more likely to find the
// tactical justification for a sacrifice.
HORIZON_PARAM(see_quiet_max_depth, 8, 0, 64);
HORIZON_PARAM(see_quiet_margin, 60, 10, 200);
HORIZON_PARAM(see_noisy_max_depth, 7, 0, 64);
HORIZON_PARAM(see_noisy_margin, 25, 5, 120);

// ---------------------------------------------------------------------------
// Evaluation
//
// Scalar weights only. The tables -- piece-square, mobility curves -- are in
// the evaluation's own headers and are fitted by Texel tuning in M9, because
// a parameter sweep walking a 64-entry table one value at a time would spend
// the whole project on it.
//
// Every term here is a middlegame/endgame pair, and the two are separate
// parameters: "a bishop pair is worth more in an open endgame" is exactly the
// kind of thing tuning should be allowed to discover or contradict.
// ---------------------------------------------------------------------------

// Two bishops cover both colour complexes, which is worth more than the sum
// of two bishops -- and worth most in an endgame where there is room to use
// them.
HORIZON_PARAM(bishop_pair_mg, 25, 0, 100);
HORIZON_PARAM(bishop_pair_eg, 50, 0, 150);

// A rook on a file with no pawns at all, or with no friendly pawn.
HORIZON_PARAM(rook_open_file_mg, 30, 0, 100);
HORIZON_PARAM(rook_open_file_eg, 12, 0, 80);
HORIZON_PARAM(rook_semi_open_file_mg, 14, 0, 60);
HORIZON_PARAM(rook_semi_open_file_eg, 8, 0, 60);

// A knight that cannot be driven off by a pawn, on a square defended by one
// of ours. Scaled by how far up the board it is, which is where an outpost
// is worth having.
HORIZON_PARAM(knight_outpost_mg, 22, 0, 80);
HORIZON_PARAM(knight_outpost_eg, 8, 0, 60);
HORIZON_PARAM(bishop_outpost_mg, 12, 0, 80);
HORIZON_PARAM(bishop_outpost_eg, 4, 0, 60);

// Pawn structure. The three classic weaknesses, each a middlegame/endgame
// pair -- an isolated pawn is a minor inconvenience with pieces on and a
// long-term loss without them, and the tuner should be free to say so.
HORIZON_PARAM(pawn_isolated_mg, 12, 0, 60);
HORIZON_PARAM(pawn_isolated_eg, 18, 0, 80);
HORIZON_PARAM(pawn_doubled_mg, 10, 0, 60);
HORIZON_PARAM(pawn_doubled_eg, 25, 0, 80);
HORIZON_PARAM(pawn_backward_mg, 12, 0, 60);
HORIZON_PARAM(pawn_backward_eg, 10, 0, 60);

// King safety. The danger grows with the square of the attack weight, so the
// divisor sets the scale and the cap is a backstop against a position with
// every piece aimed at one king.
//
// The cap has to be a backstop and not a working part of the term. Measured
// the hard way: with a divisor of 24 both kings' danger exceeded the cap in
// an ordinary middlegame, and the truncation was asymmetric -- two values
// that should have largely cancelled were each clipped to 600, leaving a
// swing of a rook out of nothing. That build lost 255 Elo. A term that is
// usually clipped is not a term, it is a constant with a sign.
//
// A single attacker scores nothing: one piece looking at a king zone is a
// normal developing move, and counting it would make the evaluation pay to
// keep its pieces at home.
HORIZON_PARAM(king_danger_divisor, 160, 16, 1024);
HORIZON_PARAM(king_danger_max, 500, 100, 2000);
HORIZON_PARAM(king_danger_min_attackers, 2, 1, 4);

// Each undefended square in the king's own zone that the enemy attacks.
HORIZON_PARAM(king_zone_weakness, 6, 0, 40);

// Threats: a piece attacked by something worth less than it, or by anything
// at all when nothing defends it. Scored for the attacker, per piece
// attacked. The evaluation runs at the end of quiescence, where the side to
// move has already had its chance to capture; what is left are threats it
// could not cash in, and a side facing two of them can usually answer only
// one.
HORIZON_PARAM(threat_by_pawn_mg, 55, 0, 200);  // a knight, bishop, rook or queen
HORIZON_PARAM(threat_by_pawn_eg, 40, 0, 200);
HORIZON_PARAM(threat_by_minor_mg, 45, 0, 200);  // a rook or queen
HORIZON_PARAM(threat_by_minor_eg, 35, 0, 200);
HORIZON_PARAM(threat_by_rook_mg, 40, 0, 200);  // a queen
HORIZON_PARAM(threat_by_rook_eg, 30, 0, 200);
HORIZON_PARAM(threat_hanging_mg, 35, 0, 200);  // any piece but a pawn, undefended
HORIZON_PARAM(threat_hanging_eg, 20, 0, 200);

// Passed pawns, beyond the rank table in terms.h. Both scale with how far up
// the pawn is -- 5r - 13 from the fourth rank on, zero before it -- because a
// pawn on the third rank is a long way from anything either king can do
// about it.
//
// King proximity, endgame only and in quarters of a centipawn per square of
// distance to the square in front of the pawn: the enemy king far away is
// worth more than our own king near, because the enemy king is the one that
// stops it.
HORIZON_PARAM(passed_king_them, 9, 0, 40);
HORIZON_PARAM(passed_king_us, 4, 0, 40);
// The square in front is empty and the enemy does not attack it: the pawn
// can actually move.
HORIZON_PARAM(passed_free_mg, 2, 0, 20);
HORIZON_PARAM(passed_free_eg, 4, 0, 20);

}  // namespace horizon::params

#endif  // HORIZON_PARAMS_H
