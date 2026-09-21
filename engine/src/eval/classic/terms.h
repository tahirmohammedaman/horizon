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

#include <iterator>

#include "horizon/score.h"
#include "horizon/types.h"
#include "horizon/weights.h"

namespace horizon::terms {

// The curves are laid out by hand so that a table reads as a table.
// clang-format off

// Indexed by the count of reachable squares in the mobility area. Knights
// reach at most 8, bishops and rooks 13 and 14, queens 27.
//
// The curves start negative on purpose. A knight with nowhere to go is not
// merely unhelpful, it is a liability -- and an evaluation that only ever
// adds for mobility will happily shuffle a piece into a corner as long as
// nothing else changes.
HORIZON_WEIGHTS(Score, KnightMobility) = {
    {-24, -61}, { -4, -16}, {  5,   2}, {8, 12}, {16, 22}, {20, 26}, {24, 32}, {28, 22}, {48, -2},
};
HORIZON_REGISTER_WEIGHTS(KnightMobility, 2);

HORIZON_WEIGHTS(Score, BishopMobility) = {
    {-30, -29}, {-18,  12}, { 0,   9}, {8, 20},  {12, 30},   {16, 36}, {22, 43},
    {29, 41},   {28, 44},   {26, 42},  {43, 35}, {15, 38}, {40, 40}, {50, -14},
};
HORIZON_REGISTER_WEIGHTS(BishopMobility, 2);

// Rook mobility is worth much more in the endgame, where an open board is
// what a rook is for, and comparatively little in a blocked middlegame.
HORIZON_WEIGHTS(Score, RookMobility) = {
    {-34, -15}, {-20,  24}, {-12, 42}, {-4, 64},  {0, 78},  {2, 82},  {7, 86}, {8, 91},
    {16, 92},   {20, 97},   {20, 97}, {34, 92}, {24, 98}, {12, 100}, {102, 70},
};
HORIZON_REGISTER_WEIGHTS(RookMobility, 2);

HORIZON_WEIGHTS(Score, QueenMobility) = {
    { 14, -35}, { 15,  34}, {16,  45}, {22, 39},  {28, 21},   {24, 104},  {34, 42},
    {40, 66},    {30, 91},    {44, 66},   {32, 118}, {40, 120}, {37, 110}, {56, 108},
    {42, 134},   {76, 90},   {43, 150},  {41, 140}, {36, 138}, {94, 106}, {29, 132},
    {100, 81},   {76, 96},   {75, 90},  {60, 96}, {72, 108}, {19, 46}, {20, 47},
};
HORIZON_REGISTER_WEIGHTS(QueenMobility, 2);

// Passed pawns, indexed by the rank the pawn has reached from its own point
// of view. The shape is the point: a passed pawn on the fourth is a small
// advantage and one on the seventh is nearly a queen, so the curve has to be
// steep rather than linear. The endgame half is much larger throughout,
// because a passed pawn is a promise that only comes due once the pieces
// that could blockade it are gone.
HORIZON_WEIGHTS(Score, PassedPawn) = {
    {0, 0},      // rank 1, where no pawn stands
    {12, 1},      // rank 2, still at home
    {4, 20},     //
    {13, 46},    //
    {19, 83},    //
    {39, 118},   //
    {103, 182},  // rank 7, one square away
    {0, 0},      // rank 8, where it is no longer a pawn
};
HORIZON_REGISTER_WEIGHTS(PassedPawn, 2);

// Connected pawns: defended by, or standing beside, another pawn. Doubled
// for a phalanx, which is worth roughly twice a single supporter. Worth more
// the further up the board, where a chain is a spearhead rather than a wall.
HORIZON_WEIGHTS(Score, Connected) = {
    {0, 0}, {4, 0}, {6, 6}, { 8, 5}, {18, 12}, {36, 20}, {34, 64}, {0, 0},
};
HORIZON_REGISTER_WEIGHTS(Connected, 2);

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
HORIZON_WEIGHTS(Score, Shelter) = {
    {-16, 0},  // 0: no pawn on the file
    {10, 0},   // 1: second rank -- directly in front of a castled king
    {7, 0},    // 2: third rank, one square advanced
    {-2, 0},    // 3
    {-7, 0},   // 4
    {-10, 0},   // 5
    { 28, 0},  // 6: far up the board, which is no shelter at all
    {0, 0},    // 7: unreachable; a pawn cannot stand on the eighth rank
};
HORIZON_REGISTER_WEIGHTS(Shelter, 2);

// Pawn storm: an enemy pawn bearing down on our king, indexed the same way --
// its relative rank from our point of view, so index 1 is a pawn that has
// reached our second rank. Close is worse, because it is about to open a file
// next to the king.
HORIZON_WEIGHTS(Score, Storm) = {
    {-12, 0},    // 0: no enemy pawn on the file
    { 86, 0},  // 1: already on our second rank
    { 18, 0},  // 2
    {-9, 0},   // 3
    {-11, 0},   // 4
    {-4, 0},   // 5
    {-8, 0},    // 6
    {0, 0},    // 7
};
HORIZON_REGISTER_WEIGHTS(Storm, 2);

// clang-format on

// The sizes are load-bearing: every one of these is indexed by a count or a
// rank the caller has already bounded, so a table one entry short is an
// out-of-bounds read rather than a wrong score. Declaring them without an
// explicit bound is what lets the registry measure them; these say what the
// bound has to be.
static_assert(std::size(KnightMobility) == 9);   // a knight reaches at most 8
static_assert(std::size(BishopMobility) == 14);  // 13
static_assert(std::size(RookMobility) == 15);    // 14
static_assert(std::size(QueenMobility) == 28);   // 27
static_assert(std::size(PassedPawn) == RANK_NB);
static_assert(std::size(Connected) == RANK_NB);
static_assert(std::size(Shelter) == RANK_NB);
static_assert(std::size(Storm) == RANK_NB);

}  // namespace horizon::terms

#endif  // HORIZON_EVAL_TERMS_H
