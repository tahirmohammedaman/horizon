// Move generation, checked against an independently written reference.
//
// Perft proves the *counts* are right at the depths somebody else published.
// This file proves the *move sets* are right at every node of a shallow walk,
// which localises a failure to one position instead of one number.
//
// The reference shares nothing with the engine: no bitboards, no magic tables,
// no precomputed rays. It steps file/rank deltas over a mailbox and decides
// legality by making the move and asking whether the king is attacked. It is
// far too slow to ship, which is the point -- a bug would have to occur in
// both implementations, in the same direction, to hide.

#include "horizon/movegen.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "horizon/notation.h"
#include "horizon/position.h"
#include "horizon/random.h"

using namespace horizon;

namespace {

// ---------------------------------------------------------------------------
// The reference implementation
// ---------------------------------------------------------------------------
namespace ref {

using Board = std::array<Piece, SQUARE_NB>;

struct State {
    Board board{};
    Color stm = WHITE;
    CastlingRights rights = NO_CASTLING;
    Square ep = SQ_NONE;
};

State from_position(const Position& pos) {
    State s;
    for (Square sq = SQ_A1; sq <= SQ_H8; ++sq) s.board[sq] = pos.piece_on(sq);
    s.stm = pos.side_to_move();
    s.rights = pos.castling_rights();
    s.ep = pos.ep_square();
    return s;
}

bool on_board(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }
Square at(int f, int r) { return Square(r * 8 + f); }

// Does the piece standing on `from` attack `to`? Rays are walked one square at
// a time; nothing is precomputed.
bool attacks(const Board& b, Square from, Square to) {
    const Piece pc = b[from];
    if (pc == NO_PIECE || from == to) return false;

    const int ff = int(file_of(from)), fr = int(rank_of(from));
    const int tf = int(file_of(to)), tr = int(rank_of(to));
    const int df = tf - ff, dr = tr - fr;
    const int adf = std::abs(df), adr = std::abs(dr);

    switch (type_of(pc)) {
        case PAWN:
            return adf == 1 && dr == (color_of(pc) == WHITE ? 1 : -1);
        case KNIGHT:
            return (adf == 1 && adr == 2) || (adf == 2 && adr == 1);
        case KING:
            return std::max(adf, adr) == 1;
        case BISHOP:
            if (adf != adr) return false;
            break;
        case ROOK:
            if (df != 0 && dr != 0) return false;
            break;
        case QUEEN:
            if (adf != adr && df != 0 && dr != 0) return false;
            break;
        default:
            return false;
    }

    const int sf = (df > 0) - (df < 0);
    const int sr = (dr > 0) - (dr < 0);
    for (int f = ff + sf, r = fr + sr; at(f, r) != to; f += sf, r += sr)
        if (b[at(f, r)] != NO_PIECE) return false;

    return true;
}

Square king_square(const Board& b, Color c) {
    for (Square s = SQ_A1; s <= SQ_H8; ++s)
        if (b[s] == make_piece(c, KING)) return s;
    return SQ_NONE;
}

bool attacked_by(const Board& b, Square s, Color by) {
    for (Square from = SQ_A1; from <= SQ_H8; ++from)
        if (b[from] != NO_PIECE && color_of(b[from]) == by && attacks(b, from, s)) return true;
    return false;
}

bool in_check(const Board& b, Color c) { return attacked_by(b, king_square(b, c), ~c); }

// Applies an engine-encoded move to the mailbox, including the two moves that
// touch a square the move does not name.
Board apply(const State& st, Move m) {
    Board b = st.board;
    const Square from = m.from_sq();
    Square to = m.to_sq();
    const Color us = st.stm;

    if (m.type_of() == CASTLING) {
        const bool kingSide = to > from;
        const Square rfrom = to;
        const Square rto = relative_square(us, kingSide ? SQ_F1 : SQ_D1);
        const Square kto = relative_square(us, kingSide ? SQ_G1 : SQ_C1);

        b[from] = b[rfrom] = NO_PIECE;
        b[kto] = make_piece(us, KING);
        b[rto] = make_piece(us, ROOK);
        return b;
    }

    if (m.type_of() == EN_PASSANT) b[at(int(file_of(to)), int(rank_of(from)))] = NO_PIECE;

    b[to] = m.type_of() == PROMOTION ? make_piece(us, m.promotion_type()) : b[from];
    b[from] = NO_PIECE;
    return b;
}

void add(std::vector<Move>& out, const State& st, Move m) {
    if (!in_check(apply(st, m), st.stm)) out.push_back(m);
}

std::vector<Move> legal_moves(const State& st) {
    std::vector<Move> out;
    const Color us = st.stm;
    const int forward = us == WHITE ? 1 : -1;

    for (Square from = SQ_A1; from <= SQ_H8; ++from) {
        const Piece pc = st.board[from];
        if (pc == NO_PIECE || color_of(pc) != us) continue;

        const int ff = int(file_of(from)), fr = int(rank_of(from));

        if (type_of(pc) == PAWN) {
            for (int df = -1; df <= 1; ++df) {
                const int tf = ff + df, tr = fr + forward;
                if (!on_board(tf, tr)) continue;

                const Square to = at(tf, tr);
                const bool diagonal = df != 0;
                const Piece target = st.board[to];

                if (diagonal) {
                    if (to == st.ep) {
                        add(out, st, Move::make<EN_PASSANT>(from, to));
                        continue;
                    }
                    if (target == NO_PIECE || color_of(target) == us) continue;
                } else if (target != NO_PIECE) {
                    continue;
                }

                if (tr == (us == WHITE ? 7 : 0))
                    for (PieceType pt : {QUEEN, ROOK, BISHOP, KNIGHT})
                        add(out, st, Move::make<PROMOTION>(from, to, pt));
                else
                    add(out, st, Move(from, to));
            }

            // Double push: both squares empty, from the home rank only.
            if (fr == (us == WHITE ? 1 : 6) && st.board[at(ff, fr + forward)] == NO_PIECE &&
                st.board[at(ff, fr + 2 * forward)] == NO_PIECE)
                add(out, st, Move(from, at(ff, fr + 2 * forward)));

            continue;
        }

        for (Square to = SQ_A1; to <= SQ_H8; ++to) {
            if (st.board[to] != NO_PIECE && color_of(st.board[to]) == us) continue;
            if (attacks(st.board, from, to)) add(out, st, Move(from, to));
        }
    }

    // Castling. Standard-chess geometry, spelled out rather than derived.
    const Rank back = relative_rank(us, RANK_1);
    const Square ksq = at(int(FILE_E), int(back));
    if (st.board[ksq] == make_piece(us, KING) && !in_check(st.board, us)) {
        struct Option {
            CastlingRights right;
            File rookFile;
            std::vector<File> empties;
            std::vector<File> kingPath;
        };
        const Option options[] = {
            {us & KING_SIDE, FILE_H, {FILE_F, FILE_G}, {FILE_F, FILE_G}},
            {us & QUEEN_SIDE, FILE_A, {FILE_B, FILE_C, FILE_D}, {FILE_C, FILE_D}},
        };

        for (const Option& o : options) {
            if (!(st.rights & o.right)) continue;

            const Square rsq = at(int(o.rookFile), int(back));
            if (st.board[rsq] != make_piece(us, ROOK)) continue;

            bool ok = true;
            for (File f : o.empties)
                if (st.board[at(int(f), int(back))] != NO_PIECE) ok = false;
            for (File f : o.kingPath)
                if (attacked_by(st.board, at(int(f), int(back)), ~us)) ok = false;

            if (ok) out.push_back(Move::make<CASTLING>(ksq, rsq));
        }
    }

    return out;
}

}  // namespace ref

// ---------------------------------------------------------------------------
// Comparison harness
// ---------------------------------------------------------------------------

std::vector<std::string> sorted_uci(const std::vector<Move>& moves) {
    std::vector<std::string> out;
    out.reserve(moves.size());
    for (Move m : moves) out.push_back(move_to_uci(m, true));
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> engine_moves(const Position& pos) {
    std::vector<Move> moves;
    for (const ExtMove& em : MoveList<LEGAL>(pos)) moves.push_back(em.move);
    return sorted_uci(moves);
}

// Walks the tree exhaustively to `depth`, comparing move sets at every node.
void compare_tree(Position& pos, int depth) {
    const auto expected = sorted_uci(ref::legal_moves(ref::from_position(pos)));
    const auto actual = engine_moves(pos);

    if (expected != actual) {
        // Only build the message when something is wrong; otherwise this runs
        // hundreds of thousands of times.
        std::string msg = "\nposition: " + pos.fen() + "\nreference:";
        for (const auto& s : expected) msg += " " + s;
        msg += "\nengine   :";
        for (const auto& s : actual) msg += " " + s;
        FAIL_CHECK(msg);
        return;
    }

    if (depth <= 1) return;

    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        pos.do_move(em.move);
        compare_tree(pos, depth - 1);
        pos.undo_move(em.move);
    }
}

// CAPTURES and QUIETS must partition NON_EVASIONS exactly -- no move in both,
// none in neither. Move ordering relies on that and nothing else checks it.
void check_partition(const Position& pos) {
    if (pos.checkers()) return;

    ExtMove buf[MAX_MOVES];
    std::vector<std::string> captures, quiets, all;

    for (ExtMove* p = buf; p != generate<CAPTURES>(pos, buf); ++p)
        captures.push_back(move_to_uci(p->move, true));
    for (ExtMove* p = buf; p != generate<QUIETS>(pos, buf); ++p)
        quiets.push_back(move_to_uci(p->move, true));
    for (ExtMove* p = buf; p != generate<NON_EVASIONS>(pos, buf); ++p)
        all.push_back(move_to_uci(p->move, true));

    std::vector<std::string> combined = captures;
    combined.insert(combined.end(), quiets.begin(), quiets.end());

    std::sort(combined.begin(), combined.end());
    std::sort(all.begin(), all.end());

    CHECK(combined == all);
    CHECK(captures.size() + quiets.size() == all.size());
}

const char* const POSITIONS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "3k4/3p4/8/K1P4r/8/8/8/8 b - - 0 1",
    "8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1",
    "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",
    "r3k2r/8/3Q4/8/8/5q2/8/R3K2R b KQkq - 0 1",
    "2K2r2/4P3/8/8/8/8/8/3k4 w - - 0 1",
    "8/8/2k5/5q2/5n2/8/5K2/8 b - - 0 1",
    "4k3/1P6/8/8/8/8/K7/8 w - - 0 1",
    // Castling that gives check along the back rank, through the square the
    // king vacated. The reference generator decides legality by making the
    // move and asking whether the king is attacked, so it sees this without
    // consulting checkSquares at all.
    "7p/8/8/8/8/8/8/1k2K2R w K - 0 1",
    "p7/8/8/8/8/8/8/R3K1k1 w Q - 0 1",
};

}  // namespace

TEST_CASE("movegen matches an independent reference, exhaustively to depth 3") {
    for (const char* fen : POSITIONS) {
        CAPTURE(std::string(fen));
        Position pos(fen);
        compare_tree(pos, 3);
    }
}

TEST_CASE("CAPTURES and QUIETS partition NON_EVASIONS") {
    PRNG rng(20260919ULL);

    for (const char* fen : POSITIONS) {
        CAPTURE(std::string(fen));
        Position pos(fen);

        // Random walks reach positions the fixed list does not, including ones
        // with an en-passant square live.
        for (int game = 0; game < 40; ++game) {
            Position p(fen);
            for (int ply = 0; ply < 12; ++ply) {
                check_partition(p);

                const MoveList<LEGAL> moves(p);
                if (moves.size() == 0) break;
                p.do_move(moves.begin()[rng.rand<std::uint64_t>() % moves.size()].move);
            }
        }
    }
}

// QUIET_CHECKS against its definition: the quiet moves after which the side
// to move is actually in check, decided by making each one and asking the
// resulting position. That does not go through gives_check() at all, which
// is the point -- the generator is built on it.
TEST_CASE("QUIET_CHECKS is exactly the quiet moves that give check") {
    PRNG rng(20260921ULL);
    int checks = 0, castlingChecks = 0;

    for (const char* fen : POSITIONS) {
        CAPTURE(std::string(fen));
        for (int game = 0; game < 40; ++game) {
            Position p(fen);
            for (int ply = 0; ply < 16; ++ply) {
                if (!p.checkers()) {
                    ExtMove buf[MAX_MOVES];
                    std::vector<std::string> generated, expected;

                    for (ExtMove* m = buf; m != generate<QUIET_CHECKS>(p, buf); ++m)
                        generated.push_back(move_to_uci(m->move, true));

                    for (ExtMove* m = buf; m != generate<QUIETS>(p, buf); ++m) {
                        const Move mv = m->move;
                        if (!p.legal(mv)) continue;
                        p.do_move(mv);
                        const bool check = bool(p.checkers());
                        p.undo_move(mv);
                        if (!check) continue;
                        expected.push_back(move_to_uci(mv, true));
                        castlingChecks += mv.type_of() == CASTLING;
                    }

                    // The generator is pseudo-legal; compare legal moves only.
                    // uci_to_move() matches against the legal list, so an
                    // illegal move comes back as none -- which legal() must
                    // never be asked about (it asserts m.is_ok()).
                    std::erase_if(generated, [&](const std::string& u) {
                        return uci_to_move(p, u) == Move::none();
                    });

                    std::sort(generated.begin(), generated.end());
                    std::sort(expected.begin(), expected.end());
                    CHECK(generated == expected);
                    checks += int(expected.size());
                }

                const MoveList<LEGAL> moves(p);
                if (moves.size() == 0) break;
                p.do_move(moves.begin()[rng.rand<std::uint64_t>() % moves.size()].move);
            }
        }
    }

    MESSAGE(checks << " quiet checks compared, " << castlingChecks << " of them castling");
    CHECK(checks > 1000);
    CHECK(castlingChecks > 0);
}

TEST_CASE("EVASIONS covers every legal move while in check") {
    PRNG rng(4242ULL);

    for (const char* fen : POSITIONS) {
        Position pos(fen);

        for (int game = 0; game < 40; ++game) {
            Position p(fen);
            for (int ply = 0; ply < 16; ++ply) {
                if (p.checkers()) {
                    ExtMove buf[MAX_MOVES];
                    std::vector<std::string> evasions;
                    for (ExtMove* q = buf; q != generate<EVASIONS>(p, buf); ++q)
                        if (p.legal(q->move)) evasions.push_back(move_to_uci(q->move, true));

                    std::sort(evasions.begin(), evasions.end());
                    CAPTURE(p.fen());
                    CHECK(evasions == engine_moves(p));
                }

                const MoveList<LEGAL> moves(p);
                if (moves.size() == 0) break;
                p.do_move(moves.begin()[rng.rand<std::uint64_t>() % moves.size()].move);
            }
        }
    }
}

TEST_CASE("pseudo_legal accepts exactly the generated moves") {
    PRNG rng(99ULL);

    for (const char* fen : POSITIONS) {
        Position p(fen);

        for (int ply = 0; ply < 24; ++ply) {
            const MoveList<LEGAL> legal(p);

            // Everything legal must be accepted.
            for (const ExtMove& em : legal) {
                CAPTURE(p.fen());
                CAPTURE(move_to_uci(em.move, true));
                CHECK(p.pseudo_legal(em.move));
            }

            // And a sweep of arbitrary encodings must not produce anything the
            // generator would not have produced. This is the property the
            // transposition table depends on.
            for (int i = 0; i < 400; ++i) {
                const Move m = Move(std::uint16_t(rng.rand<std::uint64_t>() & 0xFFFF));
                if (!m.is_ok() || !p.pseudo_legal(m)) continue;

                CAPTURE(p.fen());
                CAPTURE(move_to_uci(m, true));
                CHECK(legal.contains(m) == p.legal(m));
            }

            if (legal.size() == 0) break;
            p.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
        }
    }
}

TEST_CASE("nothing outside the legal move list survives pseudo_legal and legal") {
    // The invariant the search depends on: a move that arrives from outside
    // the generator -- a transposition-table entry, a killer, a counter-move --
    // must be accepted only if the generator would have produced it.
    //
    // This is exhaustive rather than sampled. There are only 65,536 possible
    // 16-bit encodings, so every one of them is tried against every position,
    // which is the difference between "we did not find a hole" and "there is
    // no hole in these positions".
    PRNG rng(20260919ULL);

    int positionsChecked = 0;

    for (const char* fen : POSITIONS) {
        for (int game = 0; game < 12; ++game) {
            Position pos(fen);

            for (int ply = 0; ply < 10; ++ply) {
                const MoveList<LEGAL> legal(pos);
                if (legal.size() == 0) break;

                ++positionsChecked;

                for (std::uint32_t raw = 0; raw <= 0xFFFF; ++raw) {
                    const Move m = Move(std::uint16_t(raw));
                    if (!m.is_ok() || !pos.pseudo_legal(m)) continue;

                    const bool generated = legal.contains(m);
                    const bool accepted = pos.legal(m);

                    if (accepted != generated) {
                        FAIL_CHECK("position " << pos.fen() << " move " << move_to_uci(m, true)
                                               << " raw " << raw << " type " << (raw >> 14)
                                               << ": legal()=" << accepted
                                               << " generated=" << generated);
                        return;
                    }
                }

                pos.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
            }
        }
    }

    CHECK(positionsChecked > 500);
}
