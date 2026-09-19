#include "horizon/bitboard.h"

#include <algorithm>
#include <cstdlib>

#include "horizon/attacks.h"
#include "horizon/zobrist.h"

namespace horizon {

std::uint8_t SquareDistance[SQUARE_NB][SQUARE_NB];
Bitboard BetweenBB[SQUARE_NB][SQUARE_NB];
Bitboard LineBB[SQUARE_NB][SQUARE_NB];

namespace bitboards {

void init() {
    for (Square s1 = SQ_A1; s1 <= SQ_H8; ++s1)
        for (Square s2 = SQ_A1; s2 <= SQ_H8; ++s2)
            SquareDistance[s1][s2] =
                std::uint8_t(std::max(distance<File>(s1, s2), distance<Rank>(s1, s2)));

    attacks::init();

    for (Square s1 = SQ_A1; s1 <= SQ_H8; ++s1) {
        for (PieceType pt : {BISHOP, ROOK}) {
            for (Square s2 = SQ_A1; s2 <= SQ_H8; ++s2) {
                if (!(PseudoAttacks[pt][s1] & s2)) continue;

                // The full ray through both squares, edge to edge: the
                // intersection of what each square attacks on an empty board,
                // plus the squares themselves.
                LineBB[s1][s2] = (attacks_bb(pt, s1, 0) & attacks_bb(pt, s2, 0)) | s1 | s2;

                // The squares strictly between them: each square's attacks
                // when blocked by the other. Blocking stops the ray at the
                // far endpoint, so the intersection is exactly the interior.
                BetweenBB[s1][s2] =
                    attacks_bb(pt, s1, square_bb(s2)) & attacks_bb(pt, s2, square_bb(s1));
            }
        }

        // s2 is always included, even when the squares share no ray. This is
        // what lets check evasion use a single mask: "capture the checker or
        // block it" becomes between_bb(king, checker), which degenerates
        // correctly to just the checker's square for a knight or pawn.
        for (Square s2 = SQ_A1; s2 <= SQ_H8; ++s2) BetweenBB[s1][s2] |= s2;
    }

    zobrist::init();
}

}  // namespace bitboards

std::string pretty(Bitboard b) {
    std::string s = "+---+---+---+---+---+---+---+---+\n";

    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f) s += (b & make_square(f, r)) ? "| X " : "|   ";

        s += "| " + std::to_string(1 + int(r)) + "\n+---+---+---+---+---+---+---+---+\n";
    }
    s += "  a   b   c   d   e   f   g   h\n";

    return s;
}

}  // namespace horizon
