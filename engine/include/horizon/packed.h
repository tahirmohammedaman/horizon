// The packed training record: one position, its score and its result, in 32
// bytes.
//
// This is the format the network is trained from, written by `horizon
// datagen --format packed` and `horizon pack`, and read by
// `train/format.py`. It is the one data structure the engine and the Python
// side must agree on bit for bit, so it is kept as small and as dumb as
// possible: a fixed size, little-endian, no versioning inside the record,
// and nothing in it that needs the rules of chess to decode.
//
// Layout (byte offsets):
//
//    0  u64  occupancy   bit s set = a piece on square s (a1 = 0, h8 = 63)
//    8  u8   pieces[16]  one 4-bit Piece code per set bit of `occupancy`,
//                        in ascending square order, low nibble first
//   24  i16  score       search score in centipawns, from White's side
//   26  u8   result      0 black won, 1 draw, 2 white won, 3 unknown
//   27  u8   stm         side to move, 0 white, 1 black
//   28  u16  ply         game ply, for filtering by phase of the game
//   30  u8   rule50      half-move clock, capped at 255
//   31  u8   reserved    zero
//
// The nibble is the engine's own `Piece` value -- colour in bit 3, type in
// the low three -- so decoding is a mask on either side and never a lookup
// table that could be transposed on one of them.
//
// What is *not* here: castling rights and the en-passant square. The
// network does not read them, and leaving them out is what makes 32 pieces
// fit. A record therefore unpacks to a position that evaluates identically
// and may not have the same legal moves, which is why `unpack_fen` exists
// for evaluation tests only.

#ifndef HORIZON_PACKED_H
#define HORIZON_PACKED_H

#include <bit>
#include <cstdint>
#include <string>

#include "horizon/position.h"

namespace horizon {

static_assert(std::endian::native == std::endian::little,
              "the packed record is little-endian and read without byte swapping");

enum PackedResult : std::uint8_t {
    PACKED_BLACK_WIN = 0,
    PACKED_DRAW = 1,
    PACKED_WHITE_WIN = 2,
    PACKED_UNKNOWN = 3,  // positions from an evaluation database, not a game
};

struct PackedPosition {
    std::uint64_t occupancy = 0;
    std::uint8_t pieces[16] = {};
    std::int16_t score = 0;
    std::uint8_t result = PACKED_UNKNOWN;
    std::uint8_t stm = 0;
    std::uint16_t ply = 0;
    std::uint8_t rule50 = 0;
    std::uint8_t reserved = 0;
};

static_assert(sizeof(PackedPosition) == 32);

// The most pieces a record holds: one nibble each in `pieces`. A position
// from a game never has more, but `Position::set` accepts any FEN, and the
// Lichess database has analysis-board positions with up to 63.
constexpr int PACKED_MAX_PIECES = 32;

// `pos` must have at most PACKED_MAX_PIECES pieces; callers filter first.
// `scoreWhite` is clamped to the int16 range. `result` is one of the
// PackedResult values.
PackedPosition pack(const Position& pos, int scoreWhite, std::uint8_t result);

// The piece on `s`, or NO_PIECE.
Piece packed_piece_on(const PackedPosition& p, Square s);

// A FEN with the record's placement, side to move and clocks, and no
// castling rights or en-passant square. See the note above.
std::string unpack_fen(const PackedPosition& p);

}  // namespace horizon

#endif  // HORIZON_PACKED_H
