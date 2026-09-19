#include "horizon/tt.h"

#include <algorithm>
#include <bit>

namespace horizon {

namespace {

// Packed payload layout, 64 bits:
//   0-15   move
//   16-31  score        (int16)
//   32-47  static eval  (int16)
//   48-55  depth + DEPTH_OFFSET
//   56-57  bound
//   58-63  generation
constexpr int MOVE_SHIFT = 0;
constexpr int SCORE_SHIFT = 16;
constexpr int EVAL_SHIFT = 32;
constexpr int DEPTH_SHIFT = 48;
constexpr int BOUND_SHIFT = 56;
constexpr int GENERATION_SHIFT = 58;

std::uint64_t pack(Move move, Value score, Value eval, Bound bound, int depth,
                   std::uint8_t generation) {
    const auto m = std::uint64_t(move.raw());
    const auto s = std::uint64_t(std::uint16_t(std::int16_t(score)));
    const auto e = std::uint64_t(std::uint16_t(std::int16_t(eval)));
    const auto d = std::uint64_t(std::uint8_t(std::clamp(depth + DEPTH_OFFSET, 0, 255)));

    return (m << MOVE_SHIFT) | (s << SCORE_SHIFT) | (e << EVAL_SHIFT) | (d << DEPTH_SHIFT) |
           (std::uint64_t(bound) << BOUND_SHIFT) |
           (std::uint64_t(generation) << GENERATION_SHIFT);
}

Move unpack_move(std::uint64_t data) { return Move(std::uint16_t(data >> MOVE_SHIFT)); }
Value unpack_score(std::uint64_t data) { return Value(std::int16_t(data >> SCORE_SHIFT)); }
Value unpack_eval(std::uint64_t data) { return Value(std::int16_t(data >> EVAL_SHIFT)); }
int unpack_depth(std::uint64_t data) {
    return int(std::uint8_t(data >> DEPTH_SHIFT)) - DEPTH_OFFSET;
}
Bound unpack_bound(std::uint64_t data) { return Bound((data >> BOUND_SHIFT) & 3); }
std::uint8_t unpack_generation(std::uint64_t data) {
    return std::uint8_t((data >> GENERATION_SHIFT) & 0x3F);
}

}  // namespace

void TranspositionTable::resize(std::size_t mb) {
    mb = std::max<std::size_t>(mb, 1);

    // Round down to a power of two so the index is a mask rather than a
    // modulo, which is worth more than the memory it gives up.
    std::size_t bucketCount = (mb * 1024 * 1024) / sizeof(Bucket);
    bucketCount = std::bit_floor(std::max<std::size_t>(bucketCount, 1));

    buckets_.reset();
    buckets_ = std::make_unique<Bucket[]>(bucketCount);

    bucketCount_ = bucketCount;
    mask_ = bucketCount - 1;
    generation_ = 0;
}

void TranspositionTable::clear() {
    for (std::size_t i = 0; i < bucketCount_; ++i)
        for (Entry& e : buckets_[i].entries) {
            e.checksum.store(0, std::memory_order_relaxed);
            e.data.store(0, std::memory_order_relaxed);
        }

    generation_ = 0;
}

TTData TranspositionTable::probe(Key key) const {
    const Bucket& bucket = bucket_for(key);

    for (const Entry& e : bucket.entries) {
        // Order matters only in that both halves must come from the same
        // read attempt; a mismatch is indistinguishable from a miss, which is
        // exactly the behaviour wanted.
        const std::uint64_t data = e.data.load(std::memory_order_relaxed);
        const std::uint64_t checksum = e.checksum.load(std::memory_order_relaxed);

        if ((checksum ^ data) != key || data == 0) continue;

        TTData out;
        out.is_hit = true;
        out.move = unpack_move(data);
        out.score = unpack_score(data);
        out.eval = unpack_eval(data);
        out.depth = unpack_depth(data);
        out.bound = unpack_bound(data);
        return out;
    }

    return {};
}

void TranspositionTable::store(Key key, Value score, Value eval, Bound bound, int depth,
                               Move move, int ply) {
    Bucket& bucket = bucket_for(key);

    Entry* replace = &bucket.entries[0];
    int worstValue = 0;

    for (int i = 0; i < CLUSTER_SIZE; ++i) {
        Entry& e = bucket.entries[i];
        const std::uint64_t data = e.data.load(std::memory_order_relaxed);
        const std::uint64_t checksum = e.checksum.load(std::memory_order_relaxed);
        const bool same = (checksum ^ data) == key && data != 0;

        if (data == 0 || same) {
            // An entry for this exact position is always the one to rewrite.
            // Keep the existing move when the new search did not find one --
            // a stale move is still a good ordering guess.
            if (same && !move) move = unpack_move(data);

            // A shallower result does not get to overwrite a deeper exact one,
            // unless it is exact itself or the entry is from an older search.
            if (same && bound != BOUND_EXACT && depth < unpack_depth(data) - 4 &&
                unpack_generation(data) == generation_)
                return;

            replace = &e;
            worstValue = -1;  // nothing can beat an exact slot
            break;
        }

        // Prefer to evict shallow entries, and entries from older searches.
        // Age is worth a couple of plies of depth: a deep result from three
        // searches ago is usually less useful than a shallow one from this.
        const int age = (generation_ - unpack_generation(data)) & GENERATION_MASK;
        const int value = unpack_depth(data) - 2 * age;

        if (i == 0 || value < worstValue) {
            worstValue = value;
            replace = &e;
        }
    }

    const std::uint64_t data =
        pack(move, score_to_tt(score, ply), eval, bound, depth, generation_);

    // Payload first, then the checksum that validates it. A reader that sees
    // the new checksum against the old payload fails the key test, which is
    // the whole point.
    replace->data.store(data, std::memory_order_relaxed);
    replace->checksum.store(key ^ data, std::memory_order_relaxed);
}

int TranspositionTable::hashfull() const {
    if (!bucketCount_) return 0;

    int used = 0;
    const std::size_t sample = std::min<std::size_t>(bucketCount_, 1000);

    for (std::size_t i = 0; i < sample; ++i)
        for (const Entry& e : buckets_[i].entries)
            if (e.data.load(std::memory_order_relaxed) != 0 &&
                unpack_generation(e.data.load(std::memory_order_relaxed)) == generation_)
                ++used;

    return int(used * 1000 / (sample * CLUSTER_SIZE));
}

}  // namespace horizon
