// Board state, make/unmake, and O(1) legality.
//
// The representation is the usual pair: bitboards by piece type and by colour
// for set-wise work, plus a mailbox for "what is on this square". Both are
// kept in sync by put_piece/remove_piece/move_piece, which are the only
// functions allowed to touch either.
//
// Legality is decided without making the move. set_check_info() runs after
// every make and computes, for both colours, the pieces that shield their own
// king from a slider (`blockersForKing`) and the sliders doing the shielding
// (`pinners`). A move is then illegal only if it is a blocker leaving its pin
// ray, a king walking into attack, or the en-passant case where one capture
// removes two pieces from a rank. Everything else is legal by construction.
//
// The checkSquares tables are the mirror image: the squares from which each
// piece type would give check. They make gives_check() a lookup, which move
// ordering and check extensions both want on every node.

#ifndef HORIZON_POSITION_H
#define HORIZON_POSITION_H

#include <cstdint>
#include <string>
#include <vector>

#include "horizon/attacks.h"
#include "horizon/bitboard.h"
#include "horizon/types.h"

namespace horizon {

constexpr const char* START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

// Per-ply state. Everything here either cannot be recomputed cheaply on unmake
// (the keys, the captured piece) or is wanted by search on every node (the
// check information).
struct StateInfo {
    // Copied forward from the previous ply, then adjusted.
    Key pawnKey = 0;
    Value nonPawnMaterial[COLOR_NB] = {VALUE_ZERO, VALUE_ZERO};
    CastlingRights castlingRights = NO_CASTLING;
    int rule50 = 0;
    int pliesFromNull = 0;
    Square epSquare = SQ_NONE;

    // Recomputed from scratch after every move.
    Key key = 0;
    Bitboard checkersBB = 0;
    Bitboard blockersForKing[COLOR_NB] = {0, 0};
    Bitboard pinners[COLOR_NB] = {0, 0};
    Bitboard checkSquares[PIECE_TYPE_NB] = {};
    Piece capturedPiece = NO_PIECE;

    // Ply distance back to an identical position, 0 if none. Negative when
    // that earlier occurrence was itself a repetition, which is what makes
    // three-fold distinguishable from two-fold in one comparison.
    int repetition = 0;
};

class Position {
public:
    Position() { set(START_FEN); }
    explicit Position(const std::string& fen) { set(fen); }

    // ---- setup -----------------------------------------------------------
    // Throws std::invalid_argument on a malformed FEN, leaving this position
    // untouched -- the parse happens on a temporary and is committed only once
    // it has succeeded. Without that, a rejected FEN from a GUI would leave
    // the engine holding a board with no kings on it.
    //
    // Resets the state stack, so the result has no move history.
    Position& set(const std::string& fen);
    std::string fen() const;

    // ---- piece placement -------------------------------------------------
    Piece piece_on(Square s) const { return board_[s]; }
    bool empty(Square s) const { return board_[s] == NO_PIECE; }

    Bitboard pieces(PieceType pt = ALL_PIECES) const { return byTypeBB_[pt]; }
    Bitboard pieces(Color c) const { return byColorBB_[c]; }

    template <typename... PieceTypes>
    Bitboard pieces(PieceType pt, PieceTypes... rest) const {
        return pieces(pt) | pieces(rest...);
    }
    template <typename... PieceTypes>
    Bitboard pieces(Color c, PieceTypes... pts) const {
        return pieces(c) & pieces(pts...);
    }

    template <PieceType Pt>
    int count(Color c) const {
        return pieceCount_[make_piece(c, Pt)];
    }
    template <PieceType Pt>
    int count() const {
        return count<Pt>(WHITE) + count<Pt>(BLACK);
    }
    template <PieceType Pt>
    Square square(Color c) const {
        assert(count<Pt>(c) == 1);
        return lsb(pieces(c, Pt));
    }

    // ---- game state ------------------------------------------------------
    Color side_to_move() const { return sideToMove_; }
    int game_ply() const { return gamePly_; }
    int rule50_count() const { return st().rule50; }
    Square ep_square() const { return st().epSquare; }
    Key key() const { return st().key; }
    Key pawn_key() const { return st().pawnKey; }
    Value non_pawn_material(Color c) const { return st().nonPawnMaterial[c]; }
    Value non_pawn_material() const {
        return st().nonPawnMaterial[WHITE] + st().nonPawnMaterial[BLACK];
    }
    Piece captured_piece() const { return st().capturedPiece; }

    // ---- castling --------------------------------------------------------
    CastlingRights castling_rights() const { return st().castlingRights; }
    bool can_castle(CastlingRights cr) const { return st().castlingRights & cr; }
    bool castling_impeded(CastlingRights cr) const { return pieces() & castlingPath_[cr]; }
    Square castling_rook_square(CastlingRights cr) const { return castlingRookSquare_[cr]; }

    // ---- checks and pins -------------------------------------------------
    Bitboard checkers() const { return st().checkersBB; }
    Bitboard blockers_for_king(Color c) const { return st().blockersForKing[c]; }
    Bitboard pinners(Color c) const { return st().pinners[c]; }
    Bitboard check_squares(PieceType pt) const { return st().checkSquares[pt]; }

    // Every piece of either colour attacking s, for the given occupancy.
    Bitboard attackers_to(Square s, Bitboard occupied) const;
    Bitboard attackers_to(Square s) const { return attackers_to(s, pieces()); }

    // ---- moves -----------------------------------------------------------
    bool legal(Move m) const;
    // Cheap validation of a move from an untrusted source (TT, killers, UCI).
    // Guarantees only that generate<LEGAL> could have produced it; the caller
    // still owes a legal() call.
    bool pseudo_legal(Move m) const;
    bool gives_check(Move m) const;

    // Static exchange evaluation: is the material gained by playing `m`, after
    // the whole sequence of recaptures on that square, at least `threshold`?
    //
    // Returns a bool rather than a value because every caller is asking a
    // yes/no question, and stopping as soon as the answer is decided is
    // materially cheaper than computing the exact swap-off score.
    bool see_ge(Move m, Value threshold = VALUE_ZERO) const;
    bool capture(Move m) const;
    // Capture or queen promotion -- the qsearch notion of a "noisy" move.
    bool capture_stage(Move m) const;
    Piece moved_piece(Move m) const { return board_[m.from_sq()]; }

    void do_move(Move m) { do_move(m, gives_check(m)); }
    void do_move(Move m, bool givesCheck);
    void undo_move(Move m);
    void do_null_move();
    void undo_null_move();

    // ---- draws -----------------------------------------------------------
    // Two-fold within the search tree counts as a draw, which is standard and
    // costs nothing in strength; `ply` is the distance from the root.
    bool is_draw(int ply) const;

    // True once the position has occurred three times, which is the drawing
    // rule. Distinct from has_repeated(), which fires on the second
    // occurrence -- that is what the *search* wants, because a line that can
    // be repeated once can usually be repeated again, but it is not a draw
    // yet and a game must not be adjudicated on it.
    bool is_threefold_repetition() const;

    bool has_repeated() const;
    bool is_insufficient_material() const;

    // ---- debugging -------------------------------------------------------
    // Recomputes every derived field from the mailbox and compares. Expensive;
    // for assertions and tests only.
    bool pos_is_ok() const;
    std::string pretty() const;

private:
    // Leaves every field default-constructed; only set() may use it, and only
    // as the target of a parse.
    struct Empty {};
    explicit Position(Empty) {}

    void parse_fen(const std::string& fen);
    void set_castling_right(Color c, Square rfrom);
    void set_state();
    void set_check_info();
    void update_slider_blockers(Color c);

    // True when some enemy pawn stands ready to capture on `epSq`. The en
    // passant square is only recorded when this holds, so two positions that
    // differ solely in an uncapturable ep square hash to the same key. set()
    // and do_move() must agree on this predicate or the hash breaks.
    bool ep_capture_available(Square epSq, Color capturer) const;

    void put_piece(Piece pc, Square s);
    void remove_piece(Square s);
    void move_piece(Square from, Square to);

    template <bool Do>
    void do_castling(Color us, Square from, Square& to, Square& rfrom, Square& rto);

    StateInfo& st() { return states_[stateIdx_]; }
    const StateInfo& st() const { return states_[stateIdx_]; }

    Piece board_[SQUARE_NB] = {};
    Bitboard byTypeBB_[PIECE_TYPE_NB] = {};
    Bitboard byColorBB_[COLOR_NB] = {};
    int pieceCount_[PIECE_NB] = {};

    CastlingRights castlingRightsMask_[SQUARE_NB] = {};
    Square castlingRookSquare_[CASTLING_RIGHT_NB] = {};
    Bitboard castlingPath_[CASTLING_RIGHT_NB] = {};

    Color sideToMove_ = WHITE;
    int gamePly_ = 0;

    // The state stack is owned here rather than by the caller. Indices, not
    // pointers, so the vector can grow for a long game without invalidating
    // anything, and so a Position stays trivially copyable between threads.
    std::vector<StateInfo> states_;
    std::size_t stateIdx_ = 0;
};

inline bool Position::capture(Move m) const {
    assert(m.is_ok());
    return (!empty(m.to_sq()) && m.type_of() != CASTLING) || m.type_of() == EN_PASSANT;
}

inline bool Position::capture_stage(Move m) const {
    assert(m.is_ok());
    return capture(m) || m.type_of() == PROMOTION;
}

inline void Position::put_piece(Piece pc, Square s) {
    board_[s] = pc;
    byTypeBB_[ALL_PIECES] |= s;
    byTypeBB_[type_of(pc)] |= s;
    byColorBB_[color_of(pc)] |= s;
    ++pieceCount_[pc];
}

inline void Position::remove_piece(Square s) {
    const Piece pc = board_[s];
    byTypeBB_[ALL_PIECES] ^= s;
    byTypeBB_[type_of(pc)] ^= s;
    byColorBB_[color_of(pc)] ^= s;
    board_[s] = NO_PIECE;
    --pieceCount_[pc];
}

inline void Position::move_piece(Square from, Square to) {
    const Piece pc = board_[from];
    const Bitboard fromTo = square_bb(from) | square_bb(to);
    byTypeBB_[ALL_PIECES] ^= fromTo;
    byTypeBB_[type_of(pc)] ^= fromTo;
    byColorBB_[color_of(pc)] ^= fromTo;
    board_[from] = NO_PIECE;
    board_[to] = pc;
}

}  // namespace horizon

#endif  // HORIZON_POSITION_H
