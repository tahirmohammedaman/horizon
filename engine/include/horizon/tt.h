// Transposition table.
//
// 16-byte entries, four to a 64-byte cache line, replaced by depth and age.
//
// Concurrency is handled without locks, by storing the key XOR-ed with the
// payload. A reader recovers the key by XOR-ing the two halves back together,
// so a torn read -- one half from the old entry, one from the new -- produces
// a key that does not match and is silently treated as a miss. The failure
// mode of getting this wrong is not a crash: it is a plausible-looking move
// from an unrelated position, which the search will happily play.
//
// Mate scores are stored as a distance from the current node rather than from
// the root, because the same position can be reached at different plies and a
// root-relative mate distance would be wrong at every one of them except the
// one that stored it.

#ifndef HORIZON_TT_H
#define HORIZON_TT_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "horizon/types.h"

namespace horizon {

enum Bound : std::uint8_t {
    BOUND_NONE = 0,
    BOUND_UPPER = 1,  // failed low: the true score is at most this
    BOUND_LOWER = 2,  // failed high: the true score is at least this
    BOUND_EXACT = BOUND_UPPER | BOUND_LOWER
};

// Quiescence stores at depth 0 and -1; the offset keeps the packed depth
// non-negative so an empty entry is distinguishable from a shallow one.
constexpr int DEPTH_OFFSET = 8;
constexpr int DEPTH_QS_CHECKS = 0;
constexpr int DEPTH_QS_NO_CHECKS = -1;
constexpr int DEPTH_NONE = -DEPTH_OFFSET;

struct TTData {
    Move move = Move::none();
    Value score = VALUE_NONE;
    Value eval = VALUE_NONE;
    int depth = DEPTH_NONE;
    Bound bound = BOUND_NONE;

    bool is_hit = false;
};

class TranspositionTable {
public:
    TranspositionTable() { resize(16); }

    // Rounded down to a power of two so indexing is a mask. Clears the table.
    void resize(std::size_t mb);
    void clear();

    // Called once per `go`. Entries from older searches become preferred
    // replacement candidates without having to be erased.
    void new_search() { generation_ = (generation_ + 1) & GENERATION_MASK; }

    TTData probe(Key key) const;
    void store(Key key, Value score, Value eval, Bound bound, int depth, Move move, int ply);

    // Per mille, sampled rather than counted -- the UCI `hashfull` field is
    // for a progress bar, not an audit.
    int hashfull() const;

    std::size_t size_mb() const { return bucketCount_ * sizeof(Bucket) / (1024 * 1024); }

private:
    static constexpr int CLUSTER_SIZE = 4;
    static constexpr std::uint8_t GENERATION_MASK = 0x3F;

    struct Entry {
        // key XOR data. Recovering the key is what validates the read.
        std::atomic<std::uint64_t> checksum{0};
        std::atomic<std::uint64_t> data{0};
    };

    struct alignas(64) Bucket {
        Entry entries[CLUSTER_SIZE];
    };

    static_assert(sizeof(Entry) == 16, "an entry must be exactly 16 bytes");

    const Bucket& bucket_for(Key key) const { return buckets_[key & mask_]; }
    Bucket& bucket_for(Key key) { return buckets_[key & mask_]; }

    // A plain array rather than a vector: the entries hold atomics, which are
    // neither copyable nor movable, and a vector insists on both.
    std::unique_ptr<Bucket[]> buckets_;
    std::size_t bucketCount_ = 0;
    std::size_t mask_ = 0;
    std::uint8_t generation_ = 0;
};

// Mate scores count down from the node they were found at. Converting on the
// way in and out of the table is what keeps "mate in 3" meaning the same thing
// at every ply the position turns up at.
constexpr Value score_to_tt(Value v, int ply) {
    if (v == VALUE_NONE) return VALUE_NONE;
    if (v >= VALUE_MATE_IN_MAX_PLY) return v + ply;
    if (v <= VALUE_MATED_IN_MAX_PLY) return v - ply;
    return v;
}

constexpr Value score_from_tt(Value v, int ply) {
    if (v == VALUE_NONE) return VALUE_NONE;
    if (v >= VALUE_MATE_IN_MAX_PLY) return v - ply;
    if (v <= VALUE_MATED_IN_MAX_PLY) return v + ply;
    return v;
}

}  // namespace horizon

#endif  // HORIZON_TT_H
