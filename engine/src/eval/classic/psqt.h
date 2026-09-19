// Piece-square tables: what a piece is worth for standing where it stands.
//
// The largest single evaluation term, and the one that has to come first,
// because it is what lifts the engine out of the material-only regime where
// nothing else can be measured. An engine that knows only material has no
// reason to prefer a knight on e5 to a knight on a1, so every later term --
// king safety, pawn structure, mobility -- is being added to a position the
// engine reached by accident.
//
// The tables below are written from White's point of view with rank 8 at the
// top, the way a board is drawn, and flipped at compile time. They are
// *positional deltas only*: the material value of the piece is added
// separately, so every table is centred near zero and a change to a piece's
// value does not silently change its preferred squares.
//
// These values are hand-authored starting points, not tuned ones. Texel
// tuning in M9 replaces all of them with numbers fitted to real games, and
// that is the point: the structure has to exist before it can be fitted, and
// hand values good enough to be worth measuring are cheap to write.

#ifndef HORIZON_PSQT_H
#define HORIZON_PSQT_H

#include "horizon/score.h"
#include "horizon/types.h"

namespace horizon::psqt {

namespace detail {

// Written rank 8 first, file a first, so the literal below looks like a board.
using Table = Value[SQUARE_NB];

// Pawns. Advancement is worth much more in the endgame, where a pawn on the
// sixth is a queen in waiting; in the middlegame the centre matters more than
// the rank. The dip on d2/e2 is the cost of leaving the centre pawns home,
// and the small bonus on the flanks of rank 2 is for keeping a shelter.
constexpr Table PawnMg = {
     0,   0,   0,   0,   0,   0,   0,   0,
    50,  50,  50,  50,  50,  50,  50,  50,
    10,  10,  20,  30,  30,  20,  10,  10,
     5,   5,  10,  25,  25,  10,   5,   5,
     0,   0,   0,  20,  20,   0,   0,   0,
     5,  -5, -10,   0,   0, -10,  -5,   5,
     5,  10,  10, -20, -20,  10,  10,   5,
     0,   0,   0,   0,   0,   0,   0,   0,
};

constexpr Table PawnEg = {
     0,   0,   0,   0,   0,   0,   0,   0,
    80,  80,  80,  80,  80,  80,  80,  80,
    50,  50,  50,  50,  50,  50,  50,  50,
    30,  30,  30,  30,  30,  30,  30,  30,
    20,  20,  20,  20,  20,  20,  20,  20,
    10,  10,  10,  10,  10,  10,  10,  10,
    10,  10,  10,  10,  10,  10,  10,  10,
     0,   0,   0,   0,   0,   0,   0,   0,
};

// Knights. The one piece whose value is almost entirely about centralisation,
// because its reach shrinks so sharply at the edge -- a knight on a1 attacks
// two squares, one on e4 attacks eight. Nearly the same in both phases.
constexpr Table KnightMg = {
   -50, -40, -30, -30, -30, -30, -40, -50,
   -40, -20,   0,   5,   5,   0, -20, -40,
   -30,   5,  10,  15,  15,  10,   5, -30,
   -30,   0,  15,  20,  20,  15,   0, -30,
   -30,   5,  15,  20,  20,  15,   5, -30,
   -30,   0,  10,  15,  15,  10,   0, -30,
   -40, -20,   0,   0,   0,   0, -20, -40,
   -50, -40, -30, -30, -30, -30, -40, -50,
};

constexpr Table KnightEg = {
   -50, -40, -30, -30, -30, -30, -40, -50,
   -40, -20,   0,   0,   0,   0, -20, -40,
   -30,   0,  10,  15,  15,  10,   0, -30,
   -30,   0,  15,  20,  20,  15,   0, -30,
   -30,   0,  15,  20,  20,  15,   0, -30,
   -30,   0,  10,  15,  15,  10,   0, -30,
   -40, -20,   0,   0,   0,   0, -20, -40,
   -50, -40, -30, -30, -30, -30, -40, -50,
};

// Bishops. Long diagonals and fianchetto squares, and a real penalty for the
// back rank where an undeveloped bishop sits behind its own pawns.
constexpr Table BishopMg = {
   -20, -10, -10, -10, -10, -10, -10, -20,
   -10,   0,   0,   0,   0,   0,   0, -10,
   -10,   0,   5,  10,  10,   5,   0, -10,
   -10,   5,   5,  10,  10,   5,   5, -10,
   -10,   0,  10,  10,  10,  10,   0, -10,
   -10,  10,  10,  10,  10,  10,  10, -10,
   -10,   5,   0,   0,   0,   0,   5, -10,
   -20, -10, -10, -10, -10, -10, -10, -20,
};

constexpr Table BishopEg = {
   -15,  -8,  -8,  -8,  -8,  -8,  -8, -15,
    -8,   0,   0,   0,   0,   0,   0,  -8,
    -8,   0,   5,   8,   8,   5,   0,  -8,
    -8,   3,   8,  10,  10,   8,   3,  -8,
    -8,   0,   8,  10,  10,   8,   0,  -8,
    -8,   5,   5,   8,   8,   5,   5,  -8,
    -8,   0,   0,   0,   0,   0,   0,  -8,
   -15,  -8,  -8,  -8,  -8,  -8,  -8, -15,
};

// Rooks. The seventh rank is the classic bonus and it is worth most in the
// middlegame, when there is something on the seventh to attack. Central files
// beat the edge; a1 and h1 are where rooks go to be forgotten.
constexpr Table RookMg = {
     0,   0,   0,   0,   0,   0,   0,   0,
     5,  10,  10,  10,  10,  10,  10,   5,
    -5,   0,   0,   0,   0,   0,   0,  -5,
    -5,   0,   0,   0,   0,   0,   0,  -5,
    -5,   0,   0,   0,   0,   0,   0,  -5,
    -5,   0,   0,   0,   0,   0,   0,  -5,
    -5,   0,   0,   0,   0,   0,   0,  -5,
     0,   0,   0,   5,   5,   5,   0,   0,
};

constexpr Table RookEg = {
     5,   5,   5,   5,   5,   5,   5,   5,
     5,   5,   5,   5,   5,   5,   5,   5,
     0,   0,   0,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,   0,   0,   0,
};

// Queens. Deliberately flat in the middlegame with a penalty for coming out
// early: the queen's value is in what it can do, not where it sits, and an
// early queen is a target. In the endgame centralisation is worth real points.
constexpr Table QueenMg = {
   -20, -10, -10,  -5,  -5, -10, -10, -20,
   -10,   0,   0,   0,   0,   0,   0, -10,
   -10,   0,   5,   5,   5,   5,   0, -10,
    -5,   0,   5,   5,   5,   5,   0,  -5,
     0,   0,   5,   5,   5,   5,   0,  -5,
   -10,   5,   5,   5,   5,   5,   0, -10,
   -10,   0,   5,   0,   0,   0,   0, -10,
   -20, -10, -10,  -5,  -5, -10, -10, -20,
};

constexpr Table QueenEg = {
   -10,  -5,  -5,   0,   0,  -5,  -5, -10,
    -5,   0,   5,   5,   5,   5,   0,  -5,
    -5,   5,  10,  10,  10,  10,   5,  -5,
     0,   5,  10,  15,  15,  10,   5,   0,
     0,   5,  10,  15,  15,  10,   5,   0,
    -5,   5,  10,  10,  10,  10,   5,  -5,
    -5,   0,   5,   5,   5,   5,   0,  -5,
   -10,  -5,  -5,   0,   0,  -5,  -5, -10,
};

// The king is the piece where the two phases genuinely disagree, which is the
// clearest argument for tapering at all. In the middlegame it belongs behind
// unmoved pawns on g1 or c1 and the centre is lethal; in the endgame the
// centre is where the game is won and the corner is where it is lost.
constexpr Table KingMg = {
   -60, -70, -70, -80, -80, -70, -70, -60,
   -50, -60, -60, -70, -70, -60, -60, -50,
   -40, -50, -50, -60, -60, -50, -50, -40,
   -30, -40, -40, -50, -50, -40, -40, -30,
   -20, -30, -30, -40, -40, -30, -30, -20,
   -10, -20, -20, -20, -20, -20, -20, -10,
    20,  20,  -5,  -5,  -5,  -5,  20,  20,
    20,  30,  10,   0,   0,  10,  30,  20,
};

constexpr Table KingEg = {
   -50, -40, -30, -20, -20, -30, -40, -50,
   -30, -20, -10,   0,   0, -10, -20, -30,
   -30, -10,  20,  30,  30,  20, -10, -30,
   -30, -10,  30,  40,  40,  30, -10, -30,
   -30, -10,  30,  40,  40,  30, -10, -30,
   -30, -10,  20,  30,  30,  20, -10, -30,
   -30, -30,   0,   0,   0,   0, -30, -30,
   -50, -30, -30, -30, -30, -30, -30, -50,
};

constexpr const Value* MidgameTable[PIECE_TYPE_NB] = {
    nullptr, PawnMg, KnightMg, BishopMg, RookMg, QueenMg, KingMg,
};

constexpr const Value* EndgameTable[PIECE_TYPE_NB] = {
    nullptr, PawnEg, KnightEg, BishopEg, RookEg, QueenEg, KingEg,
};

// The tables read rank 8 first; squares are numbered rank 1 first. Flip once,
// at compile time, so that nothing at runtime has to remember which way up a
// table is -- a mistake that produces an engine which plays like it is sitting
// on the wrong side of the board and is very hard to see in a score.
constexpr auto build() {
    struct Tables {
        Score value[PIECE_NB][SQUARE_NB]{};
    } tables{};

    for (int pt = PAWN; pt <= KING; ++pt) {
        for (int s = SQ_A1; s <= SQ_H8; ++s) {
            const int row = 7 - (s >> 3);
            const int index = row * 8 + (s & 7);

            const Score score{detail::MidgameTable[pt][index], detail::EndgameTable[pt][index]};

            tables.value[make_piece(WHITE, PieceType(pt))][s] = score;
            // Black's table is White's mirrored about the middle of the board,
            // and negated, so that every score is from White's point of view.
            tables.value[make_piece(BLACK, PieceType(pt))][s ^ 56] = -score;
        }
    }

    return tables;
}

inline constexpr auto Tables = build();

}  // namespace detail

// The positional value of `pc` standing on `s`, from White's point of view.
constexpr Score value(Piece pc, Square s) { return detail::Tables.value[pc][s]; }

}  // namespace horizon::psqt

#endif  // HORIZON_PSQT_H
