#include "horizon/perft.h"

#include <algorithm>

#include "horizon/movegen.h"
#include "horizon/notation.h"

namespace horizon {

PerftTable::PerftTable(std::size_t mb) {
    std::size_t count = 1;
    while (count * 2 * sizeof(Entry) <= mb * 1024 * 1024) count *= 2;

    entries_.assign(count, Entry{});
    mask_ = count - 1;
}

void PerftTable::clear() { std::fill(entries_.begin(), entries_.end(), Entry{}); }

bool PerftTable::probe(Key key, int depth, std::uint64_t& nodes) const {
    const Entry& e = entries_[key & mask_];
    if (e.depth != depth || e.key != key) return false;

    nodes = e.nodes;
    return true;
}

void PerftTable::store(Key key, int depth, std::uint64_t nodes) {
    entries_[key & mask_] = Entry{key, nodes, depth};
}

namespace {

std::uint64_t perft_impl(Position& pos, int depth, PerftTable* table) {
    const MoveList<LEGAL> moves(pos);

    // Bulk counting: at depth 1 the generated list is the answer. It is worth
    // roughly a 5x speedup, and it is also why perft(1) never exercises
    // make/unmake -- the deeper runs are what test those.
    if (depth <= 1) return moves.size();

    std::uint64_t nodes = 0;
    if (table && table->probe(pos.key(), depth, nodes)) return nodes;

    for (const ExtMove& em : moves) {
        pos.do_move(em.move);
        nodes += perft_impl(pos, depth - 1, table);
        pos.undo_move(em.move);
    }

    if (table) table->store(pos.key(), depth, nodes);
    return nodes;
}

}  // namespace

std::uint64_t perft(Position& pos, int depth, PerftTable* table) {
    if (depth <= 0) return 1;
    return perft_impl(pos, depth, table);
}

std::vector<PerftDivideEntry> perft_divide(Position& pos, int depth, PerftTable* table) {
    std::vector<PerftDivideEntry> out;
    if (depth <= 0) return out;

    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        pos.do_move(em.move);
        const std::uint64_t nodes = depth == 1 ? 1 : perft_impl(pos, depth - 1, table);
        pos.undo_move(em.move);

        out.push_back({move_to_uci(em.move), nodes});
    }

    std::sort(out.begin(), out.end(), [](const PerftDivideEntry& a, const PerftDivideEntry& b) {
        return a.move < b.move;
    });
    return out;
}

}  // namespace horizon
