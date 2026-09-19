// Perft -- enumerate the leaves of the legal move tree to a fixed depth.
//
// This is the correctness gate for the whole engine. Move generation, make,
// unmake and legality all have to be exactly right for the counts to match the
// published ones, and almost every way of getting them wrong changes a count.
//
// Running it with the hash table on and off is a separate test from running it
// at all: agreement between the two says the Zobrist key really is a function
// of the position, which is the property the transposition table depends on
// and the one whose failures otherwise surface as unexplained blunders.

#ifndef HORIZON_PERFT_H
#define HORIZON_PERFT_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "horizon/position.h"

namespace horizon {

// A small always-replace table keyed on (key, depth). Owned by the caller so
// repeated runs can share or deliberately not share it.
class PerftTable {
public:
    explicit PerftTable(std::size_t mb = 64);

    void clear();
    bool probe(Key key, int depth, std::uint64_t& nodes) const;
    void store(Key key, int depth, std::uint64_t nodes);

private:
    struct Entry {
        Key key = 0;
        std::uint64_t nodes = 0;
        int depth = -1;
    };

    std::vector<Entry> entries_;
    std::size_t mask_ = 0;
};

std::uint64_t perft(Position& pos, int depth, PerftTable* table = nullptr);

// Per-root-move breakdown, in the format every other engine prints, so a
// mismatch can be bisected against a reference by eye.
struct PerftDivideEntry {
    std::string move;
    std::uint64_t nodes;
};

std::vector<PerftDivideEntry> perft_divide(Position& pos, int depth,
                                           PerftTable* table = nullptr);

}  // namespace horizon

#endif  // HORIZON_PERFT_H
