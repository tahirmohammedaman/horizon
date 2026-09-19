// Core value types: squares, pieces, colours, moves.
//
// Square numbering is little-endian rank-file (LERF): A1 = 0, H1 = 7,
// A8 = 56, H8 = 63. This makes "north" a left shift by 8 and lets file/rank
// fall out of the low and high three bits, which the whole bitboard layer
// depends on.

#ifndef HORIZON_TYPES_H
#define HORIZON_TYPES_H

#include <cassert>
#include <cstdint>

namespace horizon {

using Bitboard = std::uint64_t;
using Key = std::uint64_t;
using Value = std::int32_t;

// ---------------------------------------------------------------------------
// Colour
// ---------------------------------------------------------------------------
enum Color : std::int8_t { WHITE, BLACK, COLOR_NB = 2 };

constexpr Color operator~(Color c) { return Color(c ^ BLACK); }

// ---------------------------------------------------------------------------
// Pieces
//
// Piece packs colour into bit 3, so colour_of() and type_of() are masks and
// make_piece() is an or. NO_PIECE = 0 and the 8..15 range for black leaves a
// 16-entry table indexable directly by Piece.
// ---------------------------------------------------------------------------
enum PieceType : std::int8_t {
    NO_PIECE_TYPE,
    PAWN,
    KNIGHT,
    BISHOP,
    ROOK,
    QUEEN,
    KING,
    ALL_PIECES = 0,
    PIECE_TYPE_NB = 7
};

enum Piece : std::int8_t {
    NO_PIECE,
    W_PAWN = PAWN,
    W_KNIGHT,
    W_BISHOP,
    W_ROOK,
    W_QUEEN,
    W_KING,
    B_PAWN = PAWN + 8,
    B_KNIGHT,
    B_BISHOP,
    B_ROOK,
    B_QUEEN,
    B_KING,
    PIECE_NB = 16
};

constexpr Piece make_piece(Color c, PieceType pt) { return Piece((c << 3) + pt); }
constexpr PieceType type_of(Piece pc) { return PieceType(pc & 7); }
constexpr bool is_ok(Piece pc) { return pc != NO_PIECE; }

// Only meaningful for an actual piece; NO_PIECE reports WHITE.
constexpr Color color_of(Piece pc) {
    assert(is_ok(pc));
    return Color(pc >> 3);
}

// ---------------------------------------------------------------------------
// Squares, files, ranks
// ---------------------------------------------------------------------------
// clang-format off
enum Square : std::int8_t {
    SQ_A1, SQ_B1, SQ_C1, SQ_D1, SQ_E1, SQ_F1, SQ_G1, SQ_H1,
    SQ_A2, SQ_B2, SQ_C2, SQ_D2, SQ_E2, SQ_F2, SQ_G2, SQ_H2,
    SQ_A3, SQ_B3, SQ_C3, SQ_D3, SQ_E3, SQ_F3, SQ_G3, SQ_H3,
    SQ_A4, SQ_B4, SQ_C4, SQ_D4, SQ_E4, SQ_F4, SQ_G4, SQ_H4,
    SQ_A5, SQ_B5, SQ_C5, SQ_D5, SQ_E5, SQ_F5, SQ_G5, SQ_H5,
    SQ_A6, SQ_B6, SQ_C6, SQ_D6, SQ_E6, SQ_F6, SQ_G6, SQ_H6,
    SQ_A7, SQ_B7, SQ_C7, SQ_D7, SQ_E7, SQ_F7, SQ_G7, SQ_H7,
    SQ_A8, SQ_B8, SQ_C8, SQ_D8, SQ_E8, SQ_F8, SQ_G8, SQ_H8,
    SQ_NONE,
    SQUARE_ZERO = 0,
    SQUARE_NB = 64
};
// clang-format on

enum File : std::int8_t {
    FILE_A,
    FILE_B,
    FILE_C,
    FILE_D,
    FILE_E,
    FILE_F,
    FILE_G,
    FILE_H,
    FILE_NB
};
enum Rank : std::int8_t {
    RANK_1,
    RANK_2,
    RANK_3,
    RANK_4,
    RANK_5,
    RANK_6,
    RANK_7,
    RANK_8,
    RANK_NB
};

constexpr Square make_square(File f, Rank r) { return Square((r << 3) + f); }
constexpr File file_of(Square s) { return File(s & 7); }
constexpr Rank rank_of(Square s) { return Rank(s >> 3); }
constexpr bool is_ok(Square s) { return s >= SQ_A1 && s <= SQ_H8; }

// Mirror vertically (A1 <-> A8). Used for colour-symmetric tables and for the
// black perspective of the NNUE feature transformer.
constexpr Square flip_rank(Square s) { return Square(s ^ SQ_A8); }
// Mirror horizontally (A1 <-> H1). Used for NNUE king-bucket mirroring.
constexpr Square flip_file(Square s) { return Square(s ^ SQ_H1); }

// Square from the given colour's point of view.
constexpr Square relative_square(Color c, Square s) { return Square(s ^ (c * 56)); }
constexpr Rank relative_rank(Color c, Rank r) { return Rank(r ^ (c * 7)); }
constexpr Rank relative_rank(Color c, Square s) { return relative_rank(c, rank_of(s)); }

// ---------------------------------------------------------------------------
// Directions
// ---------------------------------------------------------------------------
enum Direction : int {
    NORTH = 8,
    EAST = 1,
    SOUTH = -NORTH,
    WEST = -EAST,

    NORTH_EAST = NORTH + EAST,
    SOUTH_EAST = SOUTH + EAST,
    SOUTH_WEST = SOUTH + WEST,
    NORTH_WEST = NORTH + WEST
};

constexpr Direction pawn_push(Color c) { return c == WHITE ? NORTH : SOUTH; }

// ---------------------------------------------------------------------------
// Castling
// ---------------------------------------------------------------------------
enum CastlingRights : std::uint8_t {
    NO_CASTLING = 0,
    WHITE_OO = 1,
    WHITE_OOO = 2,
    BLACK_OO = 4,
    BLACK_OOO = 8,

    KING_SIDE = WHITE_OO | BLACK_OO,
    QUEEN_SIDE = WHITE_OOO | BLACK_OOO,
    WHITE_CASTLING = WHITE_OO | WHITE_OOO,
    BLACK_CASTLING = BLACK_OO | BLACK_OOO,
    ANY_CASTLING = WHITE_CASTLING | BLACK_CASTLING,

    CASTLING_RIGHT_NB = 16
};

constexpr CastlingRights castling_rights(Color c) {
    return c == WHITE ? WHITE_CASTLING : BLACK_CASTLING;
}

// `c & KING_SIDE` narrows a side-of-the-board mask to one colour's right.
constexpr CastlingRights operator&(Color c, CastlingRights cr) {
    return CastlingRights(castling_rights(c) & cr);
}

// ---------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------
constexpr Value VALUE_ZERO = 0;
constexpr Value VALUE_DRAW = 0;
constexpr Value VALUE_NONE = 32002;
constexpr Value VALUE_INFINITE = 32001;
constexpr Value VALUE_MATE = 32000;
constexpr Value MAX_PLY = 246;
constexpr Value VALUE_MATE_IN_MAX_PLY = VALUE_MATE - MAX_PLY;
constexpr Value VALUE_MATED_IN_MAX_PLY = -VALUE_MATE_IN_MAX_PLY;

constexpr Value mate_in(int ply) { return VALUE_MATE - ply; }
constexpr Value mated_in(int ply) { return ply - VALUE_MATE; }

// Material values used by the *position* layer -- game-phase counting,
// non-pawn material, SEE. HorizonClassic's tapered evaluation keeps its own
// tables; these are the single scale everything else agrees on.
constexpr Value PawnValue = 100;
constexpr Value KnightValue = 320;
constexpr Value BishopValue = 330;
constexpr Value RookValue = 500;
constexpr Value QueenValue = 950;

// Indexed by Piece, so PieceValue[captured] works without a type_of().
constexpr Value PieceValue[PIECE_NB] = {VALUE_ZERO, PawnValue,  KnightValue, BishopValue,
                                        RookValue,  QueenValue, VALUE_ZERO,  VALUE_ZERO,
                                        VALUE_ZERO, PawnValue,  KnightValue, BishopValue,
                                        RookValue,  QueenValue, VALUE_ZERO,  VALUE_ZERO};

// ---------------------------------------------------------------------------
// Move
//
// Packed into 16 bits:
//   bits  0-5   destination square
//   bits  6-11  origin square
//   bits 12-13  promotion piece type, as (PieceType - KNIGHT)
//   bits 14-15  move type
//
// Castling is encoded king-takes-own-rook rather than by the king's final
// square. That costs nothing for standard chess and leaves Chess960 open.
//
// Move(0) is the null/none move: it has from == to, which no legal move does.
// ---------------------------------------------------------------------------
enum MoveType : std::uint16_t {
    NORMAL = 0,
    PROMOTION = 1 << 14,
    EN_PASSANT = 2 << 14,
    CASTLING = 3 << 14
};

class Move {
public:
    Move() = default;
    constexpr explicit Move(std::uint16_t d) : data_(d) {}

    constexpr Move(Square from, Square to) : data_(std::uint16_t((from << 6) + to)) {}

    template <MoveType T>
    static constexpr Move make(Square from, Square to, PieceType pt = KNIGHT) {
        return Move(std::uint16_t(T + ((pt - KNIGHT) << 12) + (from << 6) + to));
    }

    constexpr Square from_sq() const { return Square((data_ >> 6) & 0x3F); }
    constexpr Square to_sq() const { return Square(data_ & 0x3F); }
    constexpr int from_to() const { return data_ & 0xFFF; }
    constexpr MoveType type_of() const { return MoveType(data_ & (3 << 14)); }
    constexpr PieceType promotion_type() const {
        return PieceType(((data_ >> 12) & 3) + KNIGHT);
    }

    // A move is "ok" if it is neither none nor null. Both encode from == to.
    constexpr bool is_ok() const { return none().data_ != data_ && null().data_ != data_; }

    static constexpr Move null() { return Move(0x41); }  // b1b1
    static constexpr Move none() { return Move(0); }

    constexpr explicit operator bool() const { return data_ != 0; }
    constexpr std::uint16_t raw() const { return data_; }

    constexpr bool operator==(const Move& m) const = default;
    constexpr bool operator!=(const Move& m) const = default;

private:
    std::uint16_t data_ = 0;
};

// ---------------------------------------------------------------------------
// Enum arithmetic
//
// These enums are used as array indices and stepped through in loops, so they
// need increment and addition. Defining them explicitly keeps the enums
// strongly typed instead of falling back to plain ints.
// ---------------------------------------------------------------------------
#define HORIZON_ENABLE_INCR_OPERATORS(T)                        \
    constexpr T& operator++(T& d) { return d = T(int(d) + 1); } \
    constexpr T& operator--(T& d) { return d = T(int(d) - 1); }

HORIZON_ENABLE_INCR_OPERATORS(PieceType)
HORIZON_ENABLE_INCR_OPERATORS(Square)
HORIZON_ENABLE_INCR_OPERATORS(File)
HORIZON_ENABLE_INCR_OPERATORS(Rank)
HORIZON_ENABLE_INCR_OPERATORS(Color)

#undef HORIZON_ENABLE_INCR_OPERATORS

constexpr Square operator+(Square s, Direction d) { return Square(int(s) + int(d)); }
constexpr Square operator-(Square s, Direction d) { return Square(int(s) - int(d)); }
constexpr Square& operator+=(Square& s, Direction d) { return s = s + d; }
constexpr Square& operator-=(Square& s, Direction d) { return s = s - d; }
constexpr Direction operator+(Direction a, Direction b) { return Direction(int(a) + int(b)); }
constexpr Direction operator*(int i, Direction d) { return Direction(i * int(d)); }

constexpr CastlingRights operator&(CastlingRights a, CastlingRights b) {
    return CastlingRights(int(a) & int(b));
}
constexpr CastlingRights operator|(CastlingRights a, CastlingRights b) {
    return CastlingRights(int(a) | int(b));
}
constexpr CastlingRights operator~(CastlingRights a) {
    return CastlingRights(~int(a) & ANY_CASTLING);
}
constexpr CastlingRights& operator|=(CastlingRights& a, CastlingRights b) { return a = a | b; }
constexpr CastlingRights& operator&=(CastlingRights& a, CastlingRights b) { return a = a & b; }

}  // namespace horizon

#endif  // HORIZON_TYPES_H
