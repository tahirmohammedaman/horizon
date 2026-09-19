// Evaluation terms other than the piece-square tables.
//
// Mobility is a table per piece type indexed by the number of squares the
// piece actually reaches, because the relationship is not linear: the step
// from two squares to five is the difference between a bad piece and an
// ordinary one, and the step from ten to thirteen is worth very little. A
// single "bonus per square" gets both ends wrong.
//
// The scalar weights live in `params.h` so SPSA can tune them (D9). The
// tables live here, destined for Texel tuning in M9 along with the
// piece-square tables -- a curve with nine entries is not something a
// parameter sweep should be walking one value at a time.

#ifndef HORIZON_EVAL_TERMS_H
#define HORIZON_EVAL_TERMS_H

#include "horizon/score.h"
#include "horizon/types.h"

namespace horizon::terms {

// Indexed by the count of reachable squares in the mobility area. Knights
// reach at most 8, bishops and rooks 13 and 14, queens 27.
//
// The curves start negative on purpose. A knight with nowhere to go is not
// merely unhelpful, it is a liability -- and an evaluation that only ever
// adds for mobility will happily shuffle a piece into a corner as long as
// nothing else changes.
constexpr Score KnightMobility[9] = {
    {-40, -40}, {-25, -25}, {-10, -10}, {0, 0}, {6, 6}, {12, 12}, {17, 17}, {20, 20}, {22, 22},
};

constexpr Score BishopMobility[14] = {
    {-35, -40}, {-20, -25}, {-6, -10}, {2, 0},  {8, 8},   {13, 15}, {17, 20},
    {21, 25},   {23, 28},   {25, 30},  {26, 32}, {27, 33}, {28, 34}, {29, 35},
};

// Rook mobility is worth much more in the endgame, where an open board is
// what a rook is for, and comparatively little in a blocked middlegame.
constexpr Score RookMobility[15] = {
    {-30, -45}, {-18, -25}, {-8, -8}, {-2, 5},  {0, 16},  {3, 26},  {6, 34}, {9, 40},
    {11, 45},   {13, 49},   {14, 52}, {15, 55}, {16, 57}, {17, 58}, {18, 60},
};

constexpr Score QueenMobility[28] = {
    {-20, -35}, {-12, -20}, {-6, -10}, {-2, 0},  {1, 8},   {3, 14},  {5, 20},
    {7, 24},    {8, 27},    {9, 30},   {10, 32}, {11, 34}, {12, 36}, {13, 37},
    {13, 38},   {14, 39},   {14, 40},  {15, 41}, {15, 42}, {16, 43}, {16, 43},
    {17, 44},   {17, 44},   {18, 45},  {18, 45}, {19, 46}, {19, 46}, {20, 47},
};

// Passed pawns, indexed by the rank the pawn has reached from its own point
// of view. The shape is the point: a passed pawn on the fourth is a small
// advantage and one on the seventh is nearly a queen, so the curve has to be
// steep rather than linear. The endgame half is much larger throughout,
// because a passed pawn is a promise that only comes due once the pieces
// that could blockade it are gone.
constexpr Score PassedPawn[RANK_NB] = {
    {0, 0},      // rank 1, where no pawn stands
    {0, 0},      // rank 2, still at home
    {5, 15},     //
    {15, 35},    //
    {35, 70},    //
    {70, 120},   //
    {130, 200},  // rank 7, one square away
    {0, 0},      // rank 8, where it is no longer a pawn
};

// Connected pawns: defended by, or standing beside, another pawn. Doubled
// for a phalanx, which is worth roughly twice a single supporter. Worth more
// the further up the board, where a chain is a spearhead rather than a wall.
constexpr Score Connected[RANK_NB] = {
    {0, 0}, {5, 2}, {8, 3}, {10, 5}, {18, 12}, {30, 25}, {50, 45}, {0, 0},
};

// King safety. Each enemy piece attacking a square in the king's zone
// contributes its weight; the total is squared, because two attackers are far
// more than twice one attacker -- an attack that cannot be answered piece for
// piece is what a king loses to.
constexpr int KingAttackWeight[PIECE_TYPE_NB] = {
    0,   // no piece
    0,   // pawn -- pawn pressure is the storm term, not this one
    20,  // knight
    20,  // bishop
    40,  // rook
    80,  // queen
    0,   // king
};

// Pawn shelter, indexed by the *relative rank of the nearest friendly pawn*
// on a file near the king -- not by its distance from the king. Index 0 is
// reserved for "no pawn on this file at all", which is worse than a pawn
// anywhere on it.
//
// Indexing by rank rather than by distance assumes the king is near its own
// back rank, which is where a king in a middlegame belongs and where this
// term is the only one that has anything to say. A king that has walked up
// the board is already being judged by its own piece-square table.
//
// Endgame values are zero throughout, not small: with the queens gone there
// is nothing left to be sheltered from, and a king that stays behind its
// pawns in an endgame is a king losing the endgame.
constexpr Score Shelter[RANK_NB] = {
    {-18, 0},  // 0: no pawn on the file
    {11, 0},   // 1: second rank -- directly in front of a castled king
    {7, 0},    // 2: third rank, one square advanced
    {1, 0},    // 3
    {-4, 0},   // 4
    {-9, 0},   // 5
    {-13, 0},  // 6: far up the board, which is no shelter at all
    {0, 0},    // 7: unreachable; a pawn cannot stand on the eighth rank
};

// Pawn storm: an enemy pawn bearing down on our king, indexed the same way --
// its relative rank from our point of view, so index 1 is a pawn that has
// reached our second rank. Close is worse, because it is about to open a file
// next to the king.
constexpr Score Storm[RANK_NB] = {
    {0, 0},    // 0: no enemy pawn on the file
    {-20, 0},  // 1: already on our second rank
    {-13, 0},  // 2
    {-7, 0},   // 3
    {-3, 0},   // 4
    {-1, 0},   // 5
    {0, 0},    // 6
    {0, 0},    // 7
};

}  // namespace horizon::terms

#endif  // HORIZON_EVAL_TERMS_H
