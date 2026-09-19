// Zobrist hashing.
//
// Each position gets a 64-bit key built by XOR-ing one random value per
// (piece, square), plus values for castling rights, en-passant file, and side
// to move. XOR is its own inverse, so make/unmake updates the key
// incrementally rather than rehashing.
//
// Keys are generated from a fixed seed, so they are identical across builds
// and machines -- required for the transposition table to be shareable and
// for opening books and test positions to hash consistently.

#ifndef HORIZON_ZOBRIST_H
#define HORIZON_ZOBRIST_H

#include "horizon/types.h"

namespace horizon::zobrist {

extern Key psq[PIECE_NB][SQUARE_NB];
extern Key enpassant[FILE_NB];
extern Key castling[CASTLING_RIGHT_NB];
extern Key side;

// Mixed into the pawn-structure key so that a pawnless position still gets a
// nonzero key, which keeps the pawn hash table from treating every pawnless
// position as one entry.
extern Key no_pawns;

void init();

}  // namespace horizon::zobrist

#endif  // HORIZON_ZOBRIST_H
