// The incremental accumulator.
//
// A stack of accumulators indexed by ply. Making a move pushes an entry that
// records only *what changed* -- at most two pieces removed and two added --
// and marks itself not yet computed. Evaluating walks back to the nearest
// computed entry and applies the recorded changes forward from there.
//
// The laziness is not an optimisation for its own sake. A transposition-table
// hit returns the stored static evaluation without calling `evaluate`, and a
// cutoff can end a node before it evaluates at all; applying every move's
// update eagerly would pay for accumulators nobody reads.
//
// In a debug build every lazily computed accumulator is compared with one
// computed from scratch (D22: anything the search trusts without checking
// gets an assertion). The whole test suite runs in Debug, so every position
// any test searches is checked.

#include <cassert>
#include <cstring>

#include "horizon/nnue.h"

#include "features.h"
#include "simd.h"

namespace horizon::nnue {

namespace {

struct Delta {
    Piece piece;
    Square square;
};

struct Entry {
    alignas(64) std::int16_t acc[COLOR_NB][HIDDEN];
    bool computed = false;

    Delta added[2];
    Delta removed[2];
    int nAdded = 0;
    int nRemoved = 0;
};

// Root, then one entry per ply the search can reach, with room for the
// quiescence search and the ply the search stops at.
constexpr int STACK_SIZE = MAX_PLY + 8;

}  // namespace

struct NnueEval::State {
    std::shared_ptr<const Network> net;
    Entry stack[STACK_SIZE];
    int top = 0;

    Entry& push() {
        assert(top + 1 < STACK_SIZE);
        Entry& e = stack[++top];
        e.computed = false;
        e.nAdded = e.nRemoved = 0;
        return e;
    }

    void apply(const Entry& from, Entry& to) const {
        for (Color c : {WHITE, BLACK}) {
            const std::int16_t* adds[2];
            const std::int16_t* subs[2];
            for (int k = 0; k < to.nAdded; ++k)
                adds[k] =
                    net->ftWeights + feature(c, to.added[k].piece, to.added[k].square) * HIDDEN;
            for (int k = 0; k < to.nRemoved; ++k)
                subs[k] = net->ftWeights +
                          feature(c, to.removed[k].piece, to.removed[k].square) * HIDDEN;
            kernels().update(to.acc[c], from.acc[c], adds, to.nAdded, subs, to.nRemoved);
        }
        to.computed = true;
    }
};

NnueEval::NnueEval() : state_(std::make_unique<State>()) {}
NnueEval::~NnueEval() = default;
NnueEval::NnueEval(NnueEval&&) noexcept = default;
NnueEval& NnueEval::operator=(NnueEval&&) noexcept = default;

void NnueEval::reset(const Position& pos) {
    State& s = *state_;
    s.net = network();
    s.top = 0;

    if (s.net) {
        refresh(*s.net, pos, WHITE, s.stack[0].acc[WHITE]);
        refresh(*s.net, pos, BLACK, s.stack[0].acc[BLACK]);
    }
    s.stack[0].computed = true;
}

// Called *before* `do_move`, so `pos` is the position the move is made from.
void NnueEval::on_make_move(const Position& pos, Move m) {
    Entry& e = state_->push();

    const Color us = pos.side_to_move();
    const Square from = m.from_sq();
    const Square to = m.to_sq();
    const Piece pc = pos.piece_on(from);

    auto add = [&](Piece p, Square s) { e.added[e.nAdded++] = {p, s}; };
    auto remove = [&](Piece p, Square s) { e.removed[e.nRemoved++] = {p, s}; };

    if (m.type_of() == CASTLING) {
        // King-takes-own-rook: `to` is the rook's square.
        const bool kingSide = to > from;
        const Piece rook = pos.piece_on(to);
        remove(pc, from);
        remove(rook, to);
        add(pc, relative_square(us, kingSide ? SQ_G1 : SQ_C1));
        add(rook, relative_square(us, kingSide ? SQ_F1 : SQ_D1));
        return;
    }

    remove(pc, from);

    if (m.type_of() == EN_PASSANT)
        remove(make_piece(~us, PAWN), Square(int(to) ^ 8));
    else if (pos.piece_on(to) != NO_PIECE)
        remove(pos.piece_on(to), to);

    add(m.type_of() == PROMOTION ? make_piece(us, m.promotion_type()) : pc, to);
}

void NnueEval::on_unmake_move() {
    assert(state_->top > 0);
    --state_->top;
}

// A null move changes nothing the accumulators hold -- they are per colour,
// not per side to move -- so the entry is an unchanged copy, computed lazily
// like any other.
void NnueEval::on_null_move() { state_->push(); }

void NnueEval::on_unmake_null() { on_unmake_move(); }

Value NnueEval::evaluate(const Position& pos) {
    State& s = *state_;
    if (!s.net) return VALUE_ZERO;

    Entry& e = s.stack[s.top];
    if (!e.computed) {
        int base = s.top;
        while (!s.stack[base].computed) --base;
        for (int i = base + 1; i <= s.top; ++i) s.apply(s.stack[i - 1], s.stack[i]);
    }

#ifndef NDEBUG
    alignas(64) std::int16_t fresh[HIDDEN];
    for (Color c : {WHITE, BLACK}) {
        refresh(*s.net, pos, c, fresh);
        assert(std::memcmp(fresh, e.acc[c], sizeof(fresh)) == 0 &&
               "incremental accumulator disagrees with a full refresh");
    }
#endif

    const Color us = pos.side_to_move();
    return output(*s.net, e.acc[us], e.acc[~us]);
}

}  // namespace horizon::nnue
