#include "horizon/zobrist.h"

#include <initializer_list>

#include "horizon/random.h"

namespace horizon::zobrist {

Key psq[PIECE_NB][SQUARE_NB];
Key enpassant[FILE_NB];
Key castling[CASTLING_RIGHT_NB];
Key side;
Key no_pawns;

void init() {
    PRNG rng(1070372ULL);

    for (Piece pc : {W_PAWN, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING, B_PAWN, B_KNIGHT,
                     B_BISHOP, B_ROOK, B_QUEEN, B_KING})
        for (Square s = SQ_A1; s <= SQ_H8; ++s) psq[pc][s] = rng.rand<Key>();

    for (File f = FILE_A; f <= FILE_H; ++f) enpassant[f] = rng.rand<Key>();

    // Castling keys are built per-right and XOR-ed together, so any
    // combination of rights has a well-defined key and a single right can be
    // removed with one XOR.
    Key rights[4];
    for (Key& k : rights) k = rng.rand<Key>();

    for (int cr = 0; cr < CASTLING_RIGHT_NB; ++cr) {
        castling[cr] = 0;
        for (int i = 0; i < 4; ++i)
            if (cr & (1 << i)) castling[cr] ^= rights[i];
    }

    side = rng.rand<Key>();
    no_pawns = rng.rand<Key>();
}

}  // namespace horizon::zobrist
