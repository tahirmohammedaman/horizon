#include "horizon/packed.h"

#include <algorithm>
#include <cassert>

namespace horizon {

PackedPosition pack(const Position& pos, int scoreWhite, std::uint8_t result) {
    assert(popcount(pos.pieces()) <= PACKED_MAX_PIECES);

    PackedPosition p;
    p.occupancy = pos.pieces();

    int n = 0;
    for (Bitboard b = p.occupancy; b; ++n) {
        const Square s = pop_lsb(b);
        p.pieces[n / 2] |= std::uint8_t(pos.piece_on(s) << (4 * (n % 2)));
    }

    p.score = std::int16_t(std::clamp(scoreWhite, -32767, 32767));
    p.result = result;
    p.stm = std::uint8_t(pos.side_to_move());
    p.ply = std::uint16_t(std::clamp(pos.game_ply(), 0, 65535));
    p.rule50 = std::uint8_t(std::clamp(pos.rule50_count(), 0, 255));
    return p;
}

Piece packed_piece_on(const PackedPosition& p, Square s) {
    const Bitboard bit = square_bb(s);
    if (!(p.occupancy & bit)) return NO_PIECE;

    const int n = popcount(p.occupancy & (bit - 1));
    return Piece((p.pieces[n / 2] >> (4 * (n % 2))) & 0xF);
}

std::string unpack_fen(const PackedPosition& p) {
    static constexpr char Glyph[] = " PNBRQK  pnbrqk";

    std::string fen;
    for (int r = RANK_8; r >= RANK_1; --r) {
        int empty = 0;
        for (int f = FILE_A; f <= FILE_H; ++f) {
            const Piece pc = packed_piece_on(p, make_square(File(f), Rank(r)));
            if (pc == NO_PIECE) {
                ++empty;
                continue;
            }
            if (empty) fen += char('0' + empty);
            empty = 0;
            fen += Glyph[pc];
        }
        if (empty) fen += char('0' + empty);
        if (r != RANK_1) fen += '/';
    }

    fen += p.stm ? " b - - " : " w - - ";
    fen += std::to_string(p.rule50) + " " + std::to_string(1 + p.ply / 2);
    return fen;
}

}  // namespace horizon
