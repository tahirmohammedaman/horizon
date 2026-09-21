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

#include <iterator>

#include "horizon/score.h"
#include "horizon/types.h"
#include "horizon/weights.h"

namespace horizon::psqt {

namespace detail {

// clang-format off

// Written rank 8 first, file a first, so the literals below look like a
// board. The bound is deliberately left off the declarations so the weight
// registry can measure them; `static_assert`s at the end of the block put it
// back.

// Pawns. Advancement is worth much more in the endgame, where a pawn on the
// sixth is a queen in waiting; in the middlegame the centre matters more than
// the rank. The dip on d2/e2 is the cost of leaving the centre pawns home,
// and the small bonus on the flanks of rank 2 is for keeping a shelter.
HORIZON_WEIGHTS(Value, PawnMg) = {
     10,   10,   10,   10,   10,   10,   10,   10,
    132,  16,  32,  -4,  84,  10,  45,  76,
     6,  39,  28,  28,  78,  80,  -6,  36,
     2,   -6,  -10,  19,  20,   6,   -15,   -20,
     -10,   -16,   -10,  16,  15,   -8,   -18,   -26,
     0,  -19, -10,   -2,   2, -12,  -22,   -11,
     -4,   0,  -2, -18, -17,   1,   3,   -10,
     10,   10,   10,   10,   10,   10,   10,   10,
};
HORIZON_REGISTER_WEIGHTS(PawnMg, 8);

HORIZON_WEIGHTS(Value, PawnEg) = {
     2,   2,   2,   2,   2,   2,   2,   2,
    48,  102,  66,  96,  54,  114,  109,  61,
    68,  52,  62,  47,  26,  37,  68,  58,
    34,  24,  30,  22,   6,  21,  24,  36,
    22,  28,  10,   6,  13,  16,  20,  26,
     8,  10,   6,   4,   6,  16,  10,  12,
    10,  14,  18,   6,  -4,  16,  16,  22,
     2,   2,   2,   2,   2,   2,   2,   2,
};
HORIZON_REGISTER_WEIGHTS(PawnEg, 8);

// Knights. The one piece whose value is almost entirely about centralisation,
// because its reach shrinks so sharply at the edge -- a knight on a1 attacks
// two squares, one on e4 attacks eight. Nearly the same in both phases.
HORIZON_WEIGHTS(Value, KnightMg) = {
   -99, -48, -26, -34, -14, -40, -48, -90,
   -28, -99,   -20,   62,   43,   36, -45, -89,
   -84,   77,  -40,  39,  76,  -1,   16,   0,
    -1,   24,  14,  16,  18,  36,   -8,   8,
   -32,   -16,  -6,  11,  22,   7,   -5, -28,
   -32,   -11,   9,  18,   8,   1,   2, -28,
   -46,   5,   16,   -4,   -4,   -6,   8, -40,
   -58, -32, -26, -32, -59,  -2, -38, -58,
};
HORIZON_REGISTER_WEIGHTS(KnightMg, 8);

HORIZON_WEIGHTS(Value, KnightEg) = {
     0, -44, -50, -48, -52, -26, -44, -92,
   -66,  16,   -20,   -30,   8,   -24, -38, -40,
   -18,   -25,  52,  24,   2,   6,   -26, -43,
   -48,   -8,  16,  30,  26,  10,   -12, -47,
   -32,   24,  16,  32,   5,  34,   12,  -9,
   -39,   4,   6,  22,  33,  17,   6,   4,
     0, -18,   -36,   14,   22,   10, -58, -61,
   -54, -29,  -5,   2, -14, -54, -31, -54,
};
HORIZON_REGISTER_WEIGHTS(KnightEg, 8);

// Bishops. Long diagonals and fianchetto squares, and a real penalty for the
// back rank where an undeveloped bishop sits behind its own pawns.
HORIZON_WEIGHTS(Value, BishopMg) = {
    29, -62,  -4, -52, -34, -34, -36, -41,
   -16,   33,   60,   16,   8,   -68,   -30,  -1,
   -32,   38,   22,  10,  -16,   -11,   -2, -18,
   -38,   14,   4,  -12,  34,   -14,   8,  32,
   -24,   -13,  -1,  -10,  31,  12,   16,  16,
    19,  10,   4,  10,   3,  46,   5,   5,
   -34,   22,   -6,   6,   14,   33,   21, -15,
   -64,  -5,   3, -17, -18,  -4,  -9,  12,
};
HORIZON_REGISTER_WEIGHTS(BishopMg, 8);

HORIZON_WEIGHTS(Value, BishopEg) = {
   -28,  -12,   0,  -4,  -16,  -30,  -38, -36,
    -32,   -2,   -25,   -8,   -12,   9,   2,  -24,
    -3,   -38,   -6,   2,   30,   20,   18,  -28,
    17,   -6,   18,  42,  12,   -1,   4,  -30,
    -6,   8,   10,  32,  24,   -2,   -2,  -29,
    -26,   6,   15,   9,   14,   5,   4,  16,
    31,   4,   26,   6,   2,   -22,   3,  16,
   -21,  -14,  -4,  -2,  -2,  17,  -8, -16,
};
HORIZON_REGISTER_WEIGHTS(BishopEg, 8);

// Rooks. The seventh rank is the classic bonus and it is worth most in the
// middlegame, when there is something on the seventh to attack. Central files
// beat the edge; a1 and h1 are where rooks go to be forgotten.
HORIZON_WEIGHTS(Value, RookMg) = {
     -8,   48,   65,   28,   -26,   -74,   -48,   -45,
     39,  -10,  38,  -46,  52,  70,  26,   24,
    12,   39,   12,   18,   12,   26,   40,  -22,
    -5,   -43,   49,   20,   6,   4,   44,  -14,
    -24,   -54,   -8,   -81,   -4,   18,   -9,  13,
    -24,   0,   -50,   -17,   -34,   -8,   -42,   9,
    -17,   -6,   -2,   12,   -2,   8,   8,  -15,
     -10,   -2,   -20,   5,   14,   16,   12,   14,
};
HORIZON_REGISTER_WEIGHTS(RookMg, 8);

HORIZON_WEIGHTS(Value, RookEg) = {
     19,   -2,   -1,   10,   14,   22,   30,   31,
     4,   6,   -6,   27,   4,   -10,   -6,   0,
     16,   -6,   10,   2,   7,   -12,   -6,   16,
     6,   16,   -22,   -16,   -12,   -8,   -16,   11,
     18,   22,   1,   28,   4,   -11,   8,   1,
     -9,   -12,   -1,   -8,   12,   15,   13,   -22,
     -23,   6,   -16,   -18,   4,   -4,   -23,   -14,
     8,   -10,   6,   -4,   -3,   -8,   4,   -9,
};
HORIZON_REGISTER_WEIGHTS(RookEg, 8);

// Queens. Deliberately flat in the middlegame with a penalty for coming out
// early: the queen's value is in what it can do, not where it sits, and an
// early queen is a target. In the endgame centralisation is worth real points.
HORIZON_WEIGHTS(Value, QueenMg) = {
    42, -32,  21,  34,  25,  -5, -66, -14,
    -4,   0,   -46,   20,   -52,   32,   38,   2,
   -11,   24,   -16,   22,   36,   45,   21,  19,
    -26,   -2,   -13,   -21,   -12,   -35,   -45,  10,
     20,   -4,   -22,   -4,   2,   -18,   -5,  -7,
   -27,   12,   -2,   6,   20,   -4,   20, -11,
     6,   0,   22,   8,   20,   9,   -6, -58,
   -58, -20, -14,   6,   0,   4, -18, -50,
};
HORIZON_REGISTER_WEIGHTS(QueenMg, 8);

HORIZON_WEIGHTS(Value, QueenEg) = {
   -49,  32,  -51,   -34,   11,  -7,  25, -44,
    -64,   38,   58,   15,   20,   24,   -24,   6,
    10,   29,  60,  -52,   9,   6,   -8,   4,
     21,   46,  32,  64,  70,  60,   60,   -8,
     -6,   23,  70,  28,  38,  94,   66,   5,
    -2,   -30,  -16,  20,  -31,  44,   -19,  -2,
     4,   -44,   -48,   -20,   -68,   -32,   -12,   0,
     8,  -6,  -68,   -40,   -54,  -52,  -58,  -6,
};
HORIZON_REGISTER_WEIGHTS(QueenEg, 8);

// The king is the piece where the two phases genuinely disagree, which is the
// clearest argument for tapering at all. In the middlegame it belongs behind
// unmoved pawns on g1 or c1 and the centre is lethal; in the endgame the
// centre is where the game is won and the corner is where it is lost.
HORIZON_WEIGHTS(Value, KingMg) = {
   -66, -101, -62, -74, -74, -58, -78, -66,
   -67, -31, -69, -48, -47, -43, -44, -40,
   -23, -40, -87, -110, -89, -60, -106, -20,
     6,   2,   5, -32, -172,  13, -55, -23,
   -48,  -2,   0, -58, -41,  -8, -17, -120,
     0,   7, -52,  -4,   4, -44, -28,  56,
    49,   7,   9,  -4,  -27,  -4,  28,  42,
    -53,  34,  13,   -22,   0,  13,  36,  28,
};
HORIZON_REGISTER_WEIGHTS(KingMg, 8);

HORIZON_WEIGHTS(Value, KingEg) = {
   -44, -32,   9,  14,  18,   4, -35, -44,
   -34,  16,  40,   45,   32,  12,  10,  18,
   -46,  14,  38,  50,  30,  38,  36,  13,
   -12,  -4,  16,  24,  28,  16,   8, -26,
   -28,  -2,   2,  30,  20,  20, -16, -48,
   -45, -30,   0,  12,   8,   8, -18, -68,
   -42, -41,   -33,   -14,   -9,   -20, -40, -65,
   -31, -66, -60, -58, -49, -65, -50, -92,
};
HORIZON_REGISTER_WEIGHTS(KingEg, 8);

// clang-format on

// Every table is 64 entries, written out as eight rows of eight. The bound
// is left off the declarations above so the weight registry can measure
// them; this is where it comes back.
static_assert(std::size(PawnMg) == SQUARE_NB && std::size(PawnEg) == SQUARE_NB);
static_assert(std::size(KnightMg) == SQUARE_NB && std::size(KnightEg) == SQUARE_NB);
static_assert(std::size(BishopMg) == SQUARE_NB && std::size(BishopEg) == SQUARE_NB);
static_assert(std::size(RookMg) == SQUARE_NB && std::size(RookEg) == SQUARE_NB);
static_assert(std::size(QueenMg) == SQUARE_NB && std::size(QueenEg) == SQUARE_NB);
static_assert(std::size(KingMg) == SQUARE_NB && std::size(KingEg) == SQUARE_NB);

constexpr const Value* MidgameTable[PIECE_TYPE_NB] = {
    nullptr, PawnMg, KnightMg, BishopMg, RookMg, QueenMg, KingMg,
};

constexpr const Value* EndgameTable[PIECE_TYPE_NB] = {
    nullptr, PawnEg, KnightEg, BishopEg, RookEg, QueenEg, KingEg,
};

struct Lookup {
    Score value[PIECE_NB][SQUARE_NB]{};
};

// The tables read rank 8 first; squares are numbered rank 1 first. Flip once
// -- at compile time in a normal build -- so that nothing at runtime has to
// remember which way up a table is. Getting that wrong produces an engine
// that plays as though it were sitting on the wrong side of the board, and
// it is very hard to see in a score.
constexpr Lookup build() {
    Lookup tables{};

    for (int pt = PAWN; pt <= KING; ++pt) {
        for (int s = SQ_A1; s <= SQ_H8; ++s) {
            const int row = 7 - (s >> 3);
            const int index = row * 8 + (s & 7);

            const Score score{MidgameTable[pt][index], EndgameTable[pt][index]};

            tables.value[make_piece(WHITE, PieceType(pt))][s] = score;
            // Black's table is White's mirrored about the middle of the board,
            // and negated, so that every score is from White's point of view.
            tables.value[make_piece(BLACK, PieceType(pt))][s ^ 56] = -score;
        }
    }

    return tables;
}

// In a tuning build this is derived state, and stale derived state is the
// quietest way for a tuner to spend an hour fitting an evaluation nobody is
// using. `weights::rebuild()` recomputes it; the tuner calls that after
// every perturbation, and a test checks that it has to.
HORIZON_WEIGHTS_CONST Lookup Tables = build();

}  // namespace detail

// The positional value of `pc` standing on `s`, from White's point of view.
HORIZON_WEIGHTS_CONST Score value(Piece pc, Square s) { return detail::Tables.value[pc][s]; }

}  // namespace horizon::psqt

#endif  // HORIZON_PSQT_H
