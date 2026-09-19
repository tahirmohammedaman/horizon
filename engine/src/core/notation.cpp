#include "horizon/notation.h"

#include "horizon/movegen.h"

namespace horizon {

namespace {

constexpr const char* PIECE_TYPE_CHARS = " PNBRQK";

}  // namespace

std::string square_to_string(Square s) {
    if (!is_ok(s)) return "-";
    return std::string{char('a' + file_of(s)), char('1' + rank_of(s))};
}

std::string move_to_uci(Move m, bool chess960) {
    if (m == Move::none()) return "(none)";
    if (m == Move::null()) return "0000";

    const Square from = m.from_sq();
    Square to = m.to_sq();

    // Standard chess expects the king's destination square, not the rook's.
    if (m.type_of() == CASTLING && !chess960)
        to = make_square(to > from ? FILE_G : FILE_C, rank_of(from));

    std::string s = square_to_string(from) + square_to_string(to);
    if (m.type_of() == PROMOTION)
        s += char(
            std::tolower(static_cast<unsigned char>(PIECE_TYPE_CHARS[m.promotion_type()])));

    return s;
}

Move uci_to_move(const Position& pos, const std::string& str) {
    // Comparing against the generated list means the parser never has to know
    // the castling encoding or reject an illegal move on its own.
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        if (str == move_to_uci(em.move, false) || str == move_to_uci(em.move, true))
            return em.move;

    return Move::none();
}

std::string move_to_san(Position& pos, Move m) {
    if (m == Move::none()) return "(none)";
    if (m == Move::null()) return "--";

    const Square from = m.from_sq();
    const Square to = m.to_sq();
    const PieceType pt = type_of(pos.moved_piece(m));

    std::string san;

    if (m.type_of() == CASTLING) {
        san = to > from ? "O-O" : "O-O-O";
    } else if (pt == PAWN) {
        if (pos.capture(m)) san += char('a' + file_of(from));
    } else {
        san += PIECE_TYPE_CHARS[pt];

        // Disambiguate against every other piece of the same type that could
        // legally play to the same square: by file if that is enough, then by
        // rank, then by both.
        Bitboard others = 0;
        for (const ExtMove& em : MoveList<LEGAL>(pos))
            if (em.move.to_sq() == to && em.move.from_sq() != from &&
                type_of(pos.moved_piece(em.move)) == pt)
                others |= em.move.from_sq();

        if (others) {
            if (!(others & file_bb(from)))
                san += char('a' + file_of(from));
            else if (!(others & rank_bb(from)))
                san += char('1' + rank_of(from));
            else
                san += square_to_string(from);
        }
    }

    if (m.type_of() != CASTLING) {
        if (pos.capture(m)) san += 'x';
        san += square_to_string(to);
        if (m.type_of() == PROMOTION) {
            san += '=';
            san += PIECE_TYPE_CHARS[m.promotion_type()];
        }
    }

    pos.do_move(m);
    if (pos.checkers()) san += MoveList<LEGAL>(pos).size() ? '+' : '#';
    pos.undo_move(m);

    return san;
}

}  // namespace horizon
