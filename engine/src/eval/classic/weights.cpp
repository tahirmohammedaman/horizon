#include "horizon/weights.h"

#include "psqt.h"
#include "terms.h"

namespace horizon::weights {

std::vector<Table>& registry() {
    // A function-local static, so a table registered from a header's dynamic
    // initializer cannot run before the vector exists. Initialization order
    // across translation units is otherwise unspecified, and a registry that
    // is sometimes empty depending on link order is a miserable thing to
    // debug.
    static std::vector<Table> tables;
    return tables;
}

#ifdef HORIZON_TEXEL

namespace {

// The twelve piece-square tables, and what each one feeds.
//
// This is the only derived state in the evaluation: every other table is
// read where it stands. The lookup `psqt::value()` reads is these tables
// flipped the right way up and negated for Black, and it is what makes a
// targeted rebuild worth having -- the tuner perturbs one integer at a time,
// a million times over, and rebuilding all 768 entries for each of them
// would cost more than the evaluations do.
struct Source {
    const Value* base;
    PieceType pt;
    bool midgame;
};

const Source SOURCES[] = {
    {psqt::detail::PawnMg, PAWN, true},     {psqt::detail::PawnEg, PAWN, false},
    {psqt::detail::KnightMg, KNIGHT, true}, {psqt::detail::KnightEg, KNIGHT, false},
    {psqt::detail::BishopMg, BISHOP, true}, {psqt::detail::BishopEg, BISHOP, false},
    {psqt::detail::RookMg, ROOK, true},     {psqt::detail::RookEg, ROOK, false},
    {psqt::detail::QueenMg, QUEEN, true},   {psqt::detail::QueenEg, QUEEN, false},
    {psqt::detail::KingMg, KING, true},     {psqt::detail::KingEg, KING, false},
};

const Source* source_of(const Value* values) {
    for (const Source& s : SOURCES)
        if (s.base == values) return &s;
    return nullptr;
}

}  // namespace

void rebuild() { psqt::detail::Tables = psqt::detail::build(); }

void rebuild(const Table& table, int index) {
    const Source* source = source_of(table.values);
    if (source == nullptr) return;  // nothing downstream of this one

    // The tables are written rank 8 first and squares are numbered rank 1
    // first, so entry `index` belongs to this square:
    const int square = (7 - index / 8) * 8 + index % 8;
    const int mirrored = square ^ 56;

    const Score score{psqt::detail::MidgameTable[source->pt][index],
                      psqt::detail::EndgameTable[source->pt][index]};

    psqt::detail::Tables.value[make_piece(WHITE, source->pt)][square] = score;
    psqt::detail::Tables.value[make_piece(BLACK, source->pt)][mirrored] = -score;
}

Registrar::Registrar(const char* name, Value* values, int count, int stride) {
    registry().push_back(Table{name, values, count, stride});
}

#else

// In a normal build the lookup is computed at compile time from tables
// nothing can change, so there is nothing to recompute.
void rebuild() {}
void rebuild(const Table&, int) {}

#endif

}  // namespace horizon::weights
