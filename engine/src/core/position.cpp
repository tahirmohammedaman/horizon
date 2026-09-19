#include "horizon/position.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "horizon/movegen.h"
#include "horizon/zobrist.h"

namespace horizon {

namespace {

// Indexed by Piece, so the gap at 7-8 (where the colour bit starts) is
// padding rather than a mistake.
constexpr const char* PIECE_CHARS = " PNBRQK..pnbrqk";

Piece piece_from_char(char c) {
    if (c == ' ' || c == '.') return NO_PIECE;
    const char* p = std::strchr(PIECE_CHARS, c);
    return p ? Piece(p - PIECE_CHARS) : NO_PIECE;
}

[[noreturn]] void bad_fen(const std::string& fen, const char* why) {
    throw std::invalid_argument(std::string("bad FEN (") + why + "): " + fen);
}

}  // namespace

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

Position& Position::set(const std::string& fen) {
    // Parsing mutates as it goes, so it happens somewhere discardable.
    Position parsed{Empty{}};
    parsed.parse_fen(fen);

    *this = std::move(parsed);
    return *this;
}

void Position::parse_fen(const std::string& fen) {
    std::memset(board_, 0, sizeof(board_));
    std::memset(byTypeBB_, 0, sizeof(byTypeBB_));
    std::memset(byColorBB_, 0, sizeof(byColorBB_));
    std::memset(pieceCount_, 0, sizeof(pieceCount_));
    std::memset(castlingRightsMask_, 0, sizeof(castlingRightsMask_));
    std::memset(castlingPath_, 0, sizeof(castlingPath_));
    for (Square& s : castlingRookSquare_) s = SQ_NONE;

    // Sized generously up front so a normal game never reallocates; do_move
    // grows it if one does.
    states_.clear();
    states_.resize(256);
    stateIdx_ = 0;

    std::istringstream ss(fen);
    std::string placement, side, castling, ep;
    int halfmove = 0, fullmove = 1;

    ss >> placement >> side >> castling >> ep;
    if (!ss) bad_fen(fen, "needs at least four fields");
    // The move counters are optional; plenty of test positions omit them.
    if (!(ss >> halfmove)) halfmove = 0;
    if (!(ss >> fullmove)) fullmove = 1;

    // 1. Piece placement, read from rank 8 down.
    File f = FILE_A;
    Rank r = RANK_8;
    for (char c : placement) {
        if (c == '/') {
            if (f != FILE_NB) bad_fen(fen, "short rank");
            if (r == RANK_1) bad_fen(fen, "too many ranks");
            --r;
            f = FILE_A;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            f = File(f + (c - '0'));
            if (f > FILE_NB) bad_fen(fen, "rank overflows");
        } else {
            const Piece pc = piece_from_char(c);
            if (pc == NO_PIECE) bad_fen(fen, "unknown piece character");
            if (f >= FILE_NB) bad_fen(fen, "rank overflows");
            put_piece(pc, make_square(f, r));
            ++f;
        }
    }
    if (r != RANK_1 || f != FILE_NB) bad_fen(fen, "wrong number of squares");
    if (count<KING>(WHITE) != 1 || count<KING>(BLACK) != 1)
        bad_fen(fen, "needs exactly two kings");

    // 2. Side to move.
    if (side == "w")
        sideToMove_ = WHITE;
    else if (side == "b")
        sideToMove_ = BLACK;
    else
        bad_fen(fen, "side to move must be w or b");

    // 3. Castling rights. Rights are stored as the rook's square so that the
    //    king-takes-rook move encoding works, and so Chess960 only needs a
    //    different parse here rather than a different make_move.
    if (castling != "-") {
        for (char c : castling) {
            const Color c_ = std::isupper(static_cast<unsigned char>(c)) ? WHITE : BLACK;
            const char u = char(std::toupper(static_cast<unsigned char>(c)));
            const Rank backRank = relative_rank(c_, RANK_1);
            Square rsq;
            if (u == 'K')
                rsq = make_square(FILE_H, backRank);
            else if (u == 'Q')
                rsq = make_square(FILE_A, backRank);
            else
                bad_fen(fen, "unsupported castling field (Shredder-FEN is M16 work)");

            if (piece_on(rsq) != make_piece(c_, ROOK) ||
                piece_on(make_square(FILE_E, backRank)) != make_piece(c_, KING))
                bad_fen(fen, "castling right without the king and rook at home");

            set_castling_right(c_, rsq);
        }
    }

    // 4. En passant square. Recorded only when a capture is actually on offer
    //    -- see ep_capture_available().
    states_[0].epSquare = SQ_NONE;
    if (ep != "-" && ep.size() == 2) {
        const Square epSq = make_square(File(ep[0] - 'a'), Rank(ep[1] - '1'));
        if (is_ok(epSq) && rank_of(epSq) == relative_rank(sideToMove_, RANK_6) &&
            ep_capture_available(epSq, sideToMove_))
            states_[0].epSquare = epSq;
    }

    states_[0].rule50 = halfmove;
    gamePly_ = std::max(2 * (fullmove - 1), 0) + (sideToMove_ == BLACK);

    set_state();

    // A position where the side that just moved is still in check cannot
    // arise from a legal game, and every later assertion assumes it cannot.
    if (attackers_to(square<KING>(~sideToMove_)) & pieces(sideToMove_))
        bad_fen(fen, "side not to move is in check");

    assert(pos_is_ok());
}

void Position::set_castling_right(Color c, Square rfrom) {
    const Square kfrom = square<KING>(c);
    const CastlingRights cr = c & (kfrom < rfrom ? KING_SIDE : QUEEN_SIDE);

    states_[0].castlingRights |= cr;
    castlingRightsMask_[kfrom] |= cr;
    castlingRightsMask_[rfrom] |= cr;
    castlingRookSquare_[cr] = rfrom;

    const Square kto = relative_square(c, (cr & KING_SIDE) ? SQ_G1 : SQ_C1);
    const Square rto = relative_square(c, (cr & KING_SIDE) ? SQ_F1 : SQ_D1);

    // between_bb() includes its second endpoint, so both destination squares
    // are in the path and must be empty. The king and rook themselves are
    // excluded because they are the pieces doing the moving.
    castlingPath_[cr] = (between_bb(rfrom, rto) | between_bb(kfrom, kto)) &
                        ~(square_bb(kfrom) | square_bb(rfrom));
}

bool Position::ep_capture_available(Square epSq, Color capturer) const {
    // The pawn that would be captured must be there, and the square it passed
    // over must be clear. A FEN can claim otherwise.
    const Square capsq = epSq - pawn_push(capturer);
    if (piece_on(capsq) != make_piece(~capturer, PAWN)) return false;
    if (!empty(epSq)) return false;

    // Pseudo-legal is the right test, not legal: it is the predicate do_move()
    // can afford on every pawn double-push, and set() must use the same one.
    return pawn_attacks_bb(~capturer, epSq) & pieces(capturer, PAWN);
}

void Position::set_state() {
    StateInfo& s = states_[stateIdx_];
    s.key = 0;
    s.pawnKey = zobrist::no_pawns;
    s.nonPawnMaterial[WHITE] = s.nonPawnMaterial[BLACK] = VALUE_ZERO;
    s.capturedPiece = NO_PIECE;
    s.repetition = 0;
    s.pliesFromNull = 0;

    for (Bitboard b = pieces(); b;) {
        const Square sq = pop_lsb(b);
        const Piece pc = piece_on(sq);
        s.key ^= zobrist::psq[pc][sq];
        if (type_of(pc) == PAWN)
            s.pawnKey ^= zobrist::psq[pc][sq];
        else if (type_of(pc) != KING)
            s.nonPawnMaterial[color_of(pc)] += PieceValue[pc];
    }

    if (s.epSquare != SQ_NONE) s.key ^= zobrist::enpassant[file_of(s.epSquare)];
    if (sideToMove_ == BLACK) s.key ^= zobrist::side;
    s.key ^= zobrist::castling[s.castlingRights];

    s.checkersBB = attackers_to(square<KING>(sideToMove_)) & pieces(~sideToMove_);
    set_check_info();
}

// blockersForKing[c] holds the pieces -- of *either* colour -- that stand
// alone between c's king and an enemy slider. Own-colour blockers are pinned;
// enemy blockers are the pieces that would deliver a discovered check.
void Position::update_slider_blockers(Color c) {
    StateInfo& s = st();
    const Square ksq = square<KING>(c);

    s.blockersForKing[c] = 0;
    s.pinners[~c] = 0;

    // Sliders that would attack the king if the board were empty.
    Bitboard snipers = ((attacks_bb<ROOK>(ksq, 0) & pieces(QUEEN, ROOK)) |
                        (attacks_bb<BISHOP>(ksq, 0) & pieces(QUEEN, BISHOP))) &
                       pieces(~c);
    const Bitboard occupancy = pieces() ^ snipers;

    while (snipers) {
        const Square sniperSq = pop_lsb(snipers);
        const Bitboard b = between_bb(ksq, sniperSq) & occupancy;

        if (b && !more_than_one(b)) {
            s.blockersForKing[c] |= b;
            if (b & pieces(c)) s.pinners[~c] |= sniperSq;
        }
    }
}

void Position::set_check_info() {
    update_slider_blockers(WHITE);
    update_slider_blockers(BLACK);

    StateInfo& s = st();
    const Square ksq = square<KING>(~sideToMove_);

    s.checkSquares[PAWN] = pawn_attacks_bb(~sideToMove_, ksq);
    s.checkSquares[KNIGHT] = attacks_bb<KNIGHT>(ksq);
    s.checkSquares[BISHOP] = attacks_bb<BISHOP>(ksq, pieces());
    s.checkSquares[ROOK] = attacks_bb<ROOK>(ksq, pieces());
    s.checkSquares[QUEEN] = s.checkSquares[BISHOP] | s.checkSquares[ROOK];
    s.checkSquares[KING] = 0;
}

std::string Position::fen() const {
    std::ostringstream ss;

    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f) {
            int empties = 0;
            while (f <= FILE_H && empty(make_square(f, r))) {
                ++empties;
                ++f;
            }
            if (empties) ss << empties;
            if (f <= FILE_H) ss << PIECE_CHARS[piece_on(make_square(f, r))];
        }
        if (r > RANK_1) ss << '/';
    }

    ss << (sideToMove_ == WHITE ? " w " : " b ");

    if (can_castle(WHITE_OO)) ss << 'K';
    if (can_castle(WHITE_OOO)) ss << 'Q';
    if (can_castle(BLACK_OO)) ss << 'k';
    if (can_castle(BLACK_OOO)) ss << 'q';
    if (!can_castle(ANY_CASTLING)) ss << '-';

    ss << ' ';
    if (ep_square() == SQ_NONE)
        ss << '-';
    else
        ss << char('a' + file_of(ep_square())) << char('1' + rank_of(ep_square()));

    ss << ' ' << rule50_count() << ' ' << (1 + (gamePly_ - (sideToMove_ == BLACK)) / 2);

    return ss.str();
}

// ---------------------------------------------------------------------------
// Attacks, legality, checks
// ---------------------------------------------------------------------------

Bitboard Position::attackers_to(Square s, Bitboard occupied) const {
    return (pawn_attacks_bb(BLACK, s) & pieces(WHITE, PAWN)) |
           (pawn_attacks_bb(WHITE, s) & pieces(BLACK, PAWN)) |
           (attacks_bb<KNIGHT>(s) & pieces(KNIGHT)) |
           (attacks_bb<ROOK>(s, occupied) & pieces(ROOK, QUEEN)) |
           (attacks_bb<BISHOP>(s, occupied) & pieces(BISHOP, QUEEN)) |
           (attacks_bb<KING>(s) & pieces(KING));
}

bool Position::legal(Move m) const {
    assert(m.is_ok());

    const Color us = sideToMove_;
    const Square from = m.from_sq();
    Square to = m.to_sq();

    assert(color_of(moved_piece(m)) == us);
    assert(piece_on(square<KING>(us)) == make_piece(us, KING));

    if (m.type_of() == CASTLING) {
        // Generation already checked the rights and that the path is clear.
        // What is left is that the king does not pass through or land on an
        // attacked square. (It cannot start on one -- castling is not
        // generated while in check.)
        to = relative_square(us, to > from ? SQ_G1 : SQ_C1);
        const Direction step = to > from ? WEST : EAST;

        for (Square s = to; s != from; s += step)
            if (attackers_to(s) & pieces(~us)) return false;

        return true;
    }

    // En passant is the one move that removes two pieces from a rank at once,
    // so it can expose the king along that rank in a way no pin test catches.
    // Test it directly against the post-move occupancy.
    if (m.type_of() == EN_PASSANT) {
        const Square ksq = square<KING>(us);
        const Square capsq = to - pawn_push(us);
        const Bitboard occupied = (pieces() ^ from ^ capsq) | to;

        assert(to == ep_square());
        assert(moved_piece(m) == make_piece(us, PAWN));
        assert(piece_on(capsq) == make_piece(~us, PAWN));

        return !(attacks_bb<ROOK>(ksq, occupied) & pieces(~us, QUEEN, ROOK)) &&
               !(attacks_bb<BISHOP>(ksq, occupied) & pieces(~us, QUEEN, BISHOP));
    }

    // A king move is legal iff the destination is not attacked once the king
    // itself is off the board -- otherwise it could "block" the slider that
    // is chasing it down the ray.
    if (type_of(piece_on(from)) == KING)
        return !(attackers_to(to, pieces() ^ from) & pieces(~us));

    // Anything else: legal unless it is a pinned piece leaving its ray.
    return !(blockers_for_king(us) & from) || aligned(from, to, square<KING>(us));
}

bool Position::pseudo_legal(Move m) const {
    if (!m.is_ok()) return false;

    // Promotion, en passant and castling each have enough preconditions that
    // regenerating and searching is both shorter and safer than restating
    // their rules here. They are also rare enough for it not to matter.
    if (m.type_of() != NORMAL) return MoveList<LEGAL>(*this).contains(m);

    // A NORMAL move must have its promotion bits clear. They are ignored when
    // the move is played, so this looks harmless -- but move ordering
    // de-duplicates the transposition-table move against the generated list by
    // comparing the raw 16 bits, and a stray bit there means the same move is
    // searched twice.
    if (m.promotion_type() != KNIGHT) return false;

    const Color us = sideToMove_;
    const Square from = m.from_sq();
    const Square to = m.to_sq();
    const Piece pc = piece_on(from);

    if (pc == NO_PIECE || color_of(pc) != us) return false;
    if (pieces(us) & to) return false;

    if (type_of(pc) == PAWN) {
        // Promotions must be encoded as PROMOTION, so rank 8 is out of bounds
        // for a NORMAL pawn move.
        if ((RANK_8_BB | RANK_1_BB) & to) return false;

        const Direction up = pawn_push(us);
        const bool capture = bool(pawn_attacks_bb(us, from) & pieces(~us) & to);
        const bool push = (from + up == to) && empty(to);
        const bool doublePush = (from + up + up == to) && relative_rank(us, from) == RANK_2 &&
                                empty(to) && empty(from + up);
        if (!capture && !push && !doublePush) return false;
    } else if (!(attacks_bb(type_of(pc), from, pieces()) & to)) {
        return false;
    }

    // Evasions must actually address the check. Cheapest correct test is to
    // let the generator decide.
    if (checkers()) {
        if (type_of(pc) != KING) {
            if (more_than_one(checkers())) return false;
            if (!(between_bb(square<KING>(us), lsb(checkers())) & to)) return false;
        } else if (attackers_to(to, pieces() ^ from) & pieces(~us)) {
            return false;
        }
    }

    return true;
}

bool Position::gives_check(Move m) const {
    assert(m.is_ok());
    assert(color_of(moved_piece(m)) == sideToMove_);

    const Square from = m.from_sq();
    const Square to = m.to_sq();

    // Direct check.
    if (check_squares(type_of(piece_on(from))) & to) return true;

    // Discovered check: the mover shields the enemy king and is stepping off
    // that ray. Castling is excluded here because the king can never be the
    // piece that discovers a check on the enemy king.
    if ((blockers_for_king(~sideToMove_) & from) &&
        !aligned(from, to, square<KING>(~sideToMove_)))
        return m.type_of() != CASTLING;

    switch (m.type_of()) {
        case NORMAL:
            return false;

        case PROMOTION:
            return attacks_bb(m.promotion_type(), to, pieces() ^ from) &
                   square<KING>(~sideToMove_);

        // The captured pawn is removed from a square on neither the from nor
        // the to ray, so it can uncover a check that neither test above sees.
        case EN_PASSANT: {
            const Square capsq = make_square(file_of(to), rank_of(from));
            const Bitboard b = (pieces() ^ from ^ capsq) | to;
            const Square ksq = square<KING>(~sideToMove_);
            return (attacks_bb<ROOK>(ksq, b) & pieces(sideToMove_, QUEEN, ROOK)) ||
                   (attacks_bb<BISHOP>(ksq, b) & pieces(sideToMove_, QUEEN, BISHOP));
        }

        // Castling. The check can only come from the rook, but it has to be
        // tested against the occupancy the move produces, not the one before
        // it: the king vacates its square as part of the same move, and a
        // rook check along the back rank can run straight through where the
        // king was standing.
        //
        // The checkSquares table cannot see that, because it was built while
        // the king was still there. Missing it means the opponent is never
        // told it is in check, generates ordinary moves instead of evasions,
        // and leaves its king to be captured.
        default: {
            const bool kingSide = to > from;
            const Square rto = relative_square(sideToMove_, kingSide ? SQ_F1 : SQ_D1);
            const Square kto = relative_square(sideToMove_, kingSide ? SQ_G1 : SQ_C1);

            // `from` is the king's square and `to` the rook's; both are
            // vacated, and both destinations become occupied.
            const Bitboard occupied = ((pieces() ^ from ^ to) | rto) | kto;

            return attacks_bb<ROOK>(rto, occupied) & square<KING>(~sideToMove_);
        }
    }
}

// Walks the exchange on `m`'s destination square, always recapturing with the
// least valuable attacker, and stops the moment the answer can no longer
// change. `res` tracks whose turn it would be to be disappointed.
//
// X-rays are handled by re-querying the sliders after each capture: removing a
// pawn from the square can reveal a bishop behind it that is now part of the
// same exchange.
bool Position::see_ge(Move m, Value threshold) const {
    assert(m.is_ok());

    // Castling captures nothing. En passant and promotions change the material
    // balance in ways this loop does not model, and both are rare enough that
    // treating them as exactly break-even costs nothing measurable.
    if (m.type_of() != NORMAL) return VALUE_ZERO >= threshold;

    const Square from = m.from_sq();
    const Square to = m.to_sq();

    // `swap` is what the side to move stands to gain, from the point of view
    // of whoever is currently deciding whether to continue the exchange. It
    // alternates sign implicitly by being subtracted each time.
    int swap = PieceValue[piece_on(to)] - threshold;
    if (swap < 0) return false;

    // Even losing the moving piece outright still clears the threshold.
    swap = PieceValue[piece_on(from)] - swap;
    if (swap <= 0) return true;

    Bitboard occupied = (pieces() ^ from) | to;
    Color stm = sideToMove_;
    Bitboard attackers = attackers_to(to, occupied);
    Bitboard stmAttackers, bb;
    int res = 1;

    while (true) {
        stm = ~stm;
        attackers &= occupied;

        if (!(stmAttackers = attackers & pieces(stm))) break;

        // A piece pinned against its own king cannot join the exchange, as
        // long as the pinner is still on the board to do the pinning.
        if (pinners(~stm) & occupied) {
            stmAttackers &= ~blockers_for_king(stm);
            if (!stmAttackers) break;
        }

        res ^= 1;

        // Least valuable attacker first; a capture that already loses the
        // argument ends it.
        if ((bb = stmAttackers & pieces(PAWN))) {
            if ((swap = PawnValue - swap) < res) break;
            occupied ^= least_significant_square_bb(bb);
            attackers |= attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN);
        } else if ((bb = stmAttackers & pieces(KNIGHT))) {
            if ((swap = KnightValue - swap) < res) break;
            occupied ^= least_significant_square_bb(bb);
        } else if ((bb = stmAttackers & pieces(BISHOP))) {
            if ((swap = BishopValue - swap) < res) break;
            occupied ^= least_significant_square_bb(bb);
            attackers |= attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN);
        } else if ((bb = stmAttackers & pieces(ROOK))) {
            if ((swap = RookValue - swap) < res) break;
            occupied ^= least_significant_square_bb(bb);
            attackers |= attacks_bb<ROOK>(to, occupied) & pieces(ROOK, QUEEN);
        } else if ((bb = stmAttackers & pieces(QUEEN))) {
            if ((swap = QueenValue - swap) < res) break;
            occupied ^= least_significant_square_bb(bb);
            attackers |= (attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN)) |
                         (attacks_bb<ROOK>(to, occupied) & pieces(ROOK, QUEEN));
        } else {
            // The king cannot capture into an square the opponent still
            // attacks, so if they have anything left, the side that just
            // moved wins the exchange by default.
            return (attackers & ~pieces(stm)) ? bool(res ^ 1) : bool(res);
        }
    }

    return bool(res);
}

// ---------------------------------------------------------------------------
// Make and unmake
// ---------------------------------------------------------------------------

void Position::do_move(Move m, bool givesCheck) {
    assert(m.is_ok());

    Key k = st().key ^ zobrist::side;

    // Push a copy of the current state. Growing the vector is safe because
    // nothing holds a pointer into it.
    if (++stateIdx_ == states_.size()) states_.resize(states_.size() * 2);
    states_[stateIdx_] = states_[stateIdx_ - 1];
    StateInfo& s = states_[stateIdx_];

    ++s.rule50;
    ++s.pliesFromNull;
    ++gamePly_;

    const Color us = sideToMove_;
    const Color them = ~us;
    const Square from = m.from_sq();
    Square to = m.to_sq();
    const Piece pc = piece_on(from);
    Piece captured = m.type_of() == EN_PASSANT ? make_piece(them, PAWN) : piece_on(to);

    assert(color_of(pc) == us);
    assert(captured == NO_PIECE || color_of(captured) == (m.type_of() != CASTLING ? them : us));
    assert(type_of(captured) != KING);

    if (m.type_of() == CASTLING) {
        // `to` is our own rook's square on entry and the king's destination on
        // exit; `captured` is that rook, not a capture.
        Square rfrom, rto;
        do_castling<true>(us, from, to, rfrom, rto);

        k ^= zobrist::psq[captured][rfrom] ^ zobrist::psq[captured][rto];
        captured = NO_PIECE;
    }

    if (captured) {
        Square capsq = to;

        if (type_of(captured) == PAWN) {
            if (m.type_of() == EN_PASSANT) {
                capsq -= pawn_push(us);
                assert(piece_on(capsq) == make_piece(them, PAWN));
            }
            s.pawnKey ^= zobrist::psq[captured][capsq];
        } else {
            s.nonPawnMaterial[them] -= PieceValue[captured];
        }

        remove_piece(capsq);
        k ^= zobrist::psq[captured][capsq];
        s.rule50 = 0;
    }

    k ^= zobrist::psq[pc][from] ^ zobrist::psq[pc][to];

    if (s.epSquare != SQ_NONE) {
        k ^= zobrist::enpassant[file_of(s.epSquare)];
        s.epSquare = SQ_NONE;
    }

    // A king or rook leaving its home square, or anything landing on a rook's
    // home square, kills the matching right. One mask lookup covers both.
    if (s.castlingRights && (castlingRightsMask_[from] | castlingRightsMask_[to])) {
        k ^= zobrist::castling[s.castlingRights];
        s.castlingRights &= ~(castlingRightsMask_[from] | castlingRightsMask_[to]);
        k ^= zobrist::castling[s.castlingRights];
    }

    if (m.type_of() != CASTLING) move_piece(from, to);

    if (type_of(pc) == PAWN) {
        if ((int(to) ^ int(from)) == 16 && ep_capture_available(to - pawn_push(us), them)) {
            s.epSquare = to - pawn_push(us);
            k ^= zobrist::enpassant[file_of(s.epSquare)];
        } else if (m.type_of() == PROMOTION) {
            const Piece promotion = make_piece(us, m.promotion_type());

            remove_piece(to);
            put_piece(promotion, to);

            k ^= zobrist::psq[pc][to] ^ zobrist::psq[promotion][to];
            s.pawnKey ^= zobrist::psq[pc][to];
            s.nonPawnMaterial[us] += PieceValue[promotion];
        }

        s.pawnKey ^= zobrist::psq[pc][from] ^ zobrist::psq[pc][to];
        s.rule50 = 0;
    }

    s.capturedPiece = captured;
    s.key = k;
    s.checkersBB = givesCheck ? attackers_to(square<KING>(them)) & pieces(us) : Bitboard(0);

    // `givesCheck` comes from the caller, and do_move cannot tell a wrong
    // answer from a right one -- it simply believes it. A false negative is
    // silent and fatal: the opponent is told it is not in check, generates
    // ordinary moves instead of evasions, and loses its king a ply later.
    //
    // So debug builds check every single move. This is not paranoia; it is
    // the assertion that would have caught the castling-discovers-check bug
    // the first time any test castled into a back-rank check, instead of
    // after 1500 games.
    assert(s.checkersBB == (attackers_to(square<KING>(them)) & pieces(us)));

    sideToMove_ = them;
    set_check_info();

    // Repetition. Only positions an even number of plies back can match, and
    // only within the irreversible window bounded by rule50 and the last null
    // move. A negative distance marks a position that was already a
    // repetition, which turns the three-fold test into one comparison.
    s.repetition = 0;
    const int end = std::min(s.rule50, s.pliesFromNull);
    if (end >= 4) {
        for (int i = 4; i <= end; i += 2) {
            const StateInfo& prev = states_[stateIdx_ - std::size_t(i)];
            if (prev.key == s.key) {
                s.repetition = prev.repetition ? -i : i;
                break;
            }
        }
    }

    assert(pos_is_ok());
}

void Position::undo_move(Move m) {
    assert(m.is_ok());
    assert(stateIdx_ > 0);

    sideToMove_ = ~sideToMove_;

    const Color us = sideToMove_;
    const Square from = m.from_sq();
    Square to = m.to_sq();

    if (m.type_of() == PROMOTION) {
        assert(relative_rank(us, to) == RANK_8);
        assert(type_of(piece_on(to)) == m.promotion_type());
        remove_piece(to);
        put_piece(make_piece(us, PAWN), to);
    }

    if (m.type_of() == CASTLING) {
        Square rfrom, rto;
        do_castling<false>(us, from, to, rfrom, rto);
    } else {
        move_piece(to, from);

        if (st().capturedPiece) {
            Square capsq = to;
            if (m.type_of() == EN_PASSANT) capsq -= pawn_push(us);
            put_piece(st().capturedPiece, capsq);
        }
    }

    --stateIdx_;
    --gamePly_;

    assert(pos_is_ok());
}

// Do = true moves king and rook to their castled squares, Do = false puts them
// back. Both pieces are lifted before either is placed, because in Chess960 a
// destination can be the other piece's origin.
template <bool Do>
void Position::do_castling(Color us, Square from, Square& to, Square& rfrom, Square& rto) {
    const bool kingSide = to > from;

    rfrom = to;  // the move encodes king-takes-own-rook
    rto = relative_square(us, kingSide ? SQ_F1 : SQ_D1);
    to = relative_square(us, kingSide ? SQ_G1 : SQ_C1);

    remove_piece(Do ? from : to);
    remove_piece(Do ? rfrom : rto);
    put_piece(make_piece(us, KING), Do ? to : from);
    put_piece(make_piece(us, ROOK), Do ? rto : rfrom);
}

void Position::do_null_move() {
    assert(!checkers());

    if (++stateIdx_ == states_.size()) states_.resize(states_.size() * 2);
    states_[stateIdx_] = states_[stateIdx_ - 1];
    StateInfo& s = states_[stateIdx_];

    if (s.epSquare != SQ_NONE) {
        s.key ^= zobrist::enpassant[file_of(s.epSquare)];
        s.epSquare = SQ_NONE;
    }

    s.key ^= zobrist::side;
    s.rule50++;
    s.pliesFromNull = 0;
    s.capturedPiece = NO_PIECE;
    // Nothing before the null move can repeat across it, so the window resets.
    s.repetition = 0;

    sideToMove_ = ~sideToMove_;
    set_check_info();

    assert(pos_is_ok());
}

void Position::undo_null_move() {
    assert(!checkers());
    assert(stateIdx_ > 0);

    --stateIdx_;
    sideToMove_ = ~sideToMove_;
}

// ---------------------------------------------------------------------------
// Draws
// ---------------------------------------------------------------------------

bool Position::is_draw(int ply) const {
    if (st().rule50 > 99 && (!checkers() || MoveList<LEGAL>(*this).size())) return true;
    if (is_insufficient_material()) return true;

    // Inside the search tree a single repetition is enough; from the root, the
    // position must have occurred twice before.
    return st().repetition && st().repetition < ply;
}

// `repetition` is negative when the earlier occurrence this position matched
// was itself a repetition -- so a negative value means at least three.
bool Position::is_threefold_repetition() const { return st().repetition < 0; }

bool Position::has_repeated() const {
    std::size_t idx = stateIdx_;
    int end = std::min(st().rule50, st().pliesFromNull);
    while (end-- >= 4) {
        if (states_[idx].repetition) return true;
        if (idx == 0) break;
        --idx;
    }
    return false;
}

bool Position::is_insufficient_material() const {
    if (pieces(PAWN) || pieces(ROOK) || pieces(QUEEN)) return false;

    const int minors = count<KNIGHT>() + count<BISHOP>();
    if (minors <= 1) return true;  // K, K+N, K+B

    // KNN vs K cannot be forced, but the 50-move rule handles it and calling
    // it a draw here would lose won-by-blunder positions. Two bishops of
    // opposite colour, or bishop + knight, are wins.
    if (count<BISHOP>() == 2 && count<KNIGHT>() == 0)
        return bool(pieces(WHITE, BISHOP)) && bool(pieces(BLACK, BISHOP)) &&
               bool(pieces(BISHOP) & DARK_SQUARES) != bool(pieces(BISHOP) & ~DARK_SQUARES);

    return false;
}

// ---------------------------------------------------------------------------
// Debugging
// ---------------------------------------------------------------------------

std::string Position::pretty() const {
    std::string s = "\n +---+---+---+---+---+---+---+---+\n";

    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f) {
            s += " | ";
            s += PIECE_CHARS[piece_on(make_square(f, r))];
        }
        s += " | " + std::to_string(1 + int(r)) + "\n +---+---+---+---+---+---+---+---+\n";
    }
    s += "   a   b   c   d   e   f   g   h\n\nFen: " + fen() + "\n";

    std::ostringstream ss;
    ss << "Key: " << std::hex << std::uppercase << key() << "\n";
    return s + ss.str();
}

bool Position::pos_is_ok() const {
    if (piece_on(square<KING>(WHITE)) != W_KING || piece_on(square<KING>(BLACK)) != B_KING)
        return false;

    // The side that just moved must not be in check.
    if (attackers_to(square<KING>(~sideToMove_)) & pieces(sideToMove_)) return false;

    if (ep_square() != SQ_NONE && relative_rank(sideToMove_, ep_square()) != RANK_6)
        return false;

    // Mailbox and bitboards must agree, in both directions.
    if ((pieces(WHITE) & pieces(BLACK)) || (pieces(WHITE) | pieces(BLACK)) != pieces())
        return false;

    for (PieceType p1 = PAWN; p1 <= KING; ++p1)
        for (PieceType p2 = PieceType(p1 + 1); p2 <= KING; ++p2)
            if (pieces(p1) & pieces(p2)) return false;

    int seen[PIECE_NB] = {};
    for (Square sq = SQ_A1; sq <= SQ_H8; ++sq) {
        const Piece pc = piece_on(sq);
        if (pc == NO_PIECE) {
            if (pieces() & sq) return false;
            continue;
        }
        if (!(pieces(color_of(pc), type_of(pc)) & sq)) return false;
        ++seen[pc];
    }
    for (int pc = 0; pc < PIECE_NB; ++pc)
        if (seen[pc] != pieceCount_[pc]) return false;

    return true;
}

}  // namespace horizon
