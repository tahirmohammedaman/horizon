// Transposition table.
//
// The failure mode this file exists to catch is not a crash. A TT bug returns
// a plausible score and a legal-looking move belonging to a different
// position, and the search plays it. That shows up as "the engine blunders
// occasionally" months later, so the invariants are worth pinning down now.

#include "horizon/tt.h"

#include <doctest/doctest.h>

#include <set>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/position.h"
#include "horizon/random.h"

using namespace horizon;

TEST_CASE("a stored entry reads back") {
    TranspositionTable tt;
    tt.resize(1);

    const Key key = 0x123456789ABCDEFULL;
    const Move move = Move(SQ_E2, SQ_E4);

    CHECK_FALSE(tt.probe(key).is_hit);

    tt.store(key, 42, 17, BOUND_EXACT, 8, move, 0);

    const TTData hit = tt.probe(key);
    REQUIRE(hit.is_hit);
    CHECK(hit.score == 42);
    CHECK(hit.eval == 17);
    CHECK(hit.bound == BOUND_EXACT);
    CHECK(hit.depth == 8);
    CHECK(hit.move == move);
}

TEST_CASE("a key that was never stored is never a hit") {
    TranspositionTable tt;
    tt.resize(1);

    PRNG rng(12345ULL);

    std::vector<Key> stored;
    for (int i = 0; i < 2000; ++i) {
        const Key k = rng.rand<Key>();
        stored.push_back(k);
        tt.store(k, Value(i), VALUE_NONE, BOUND_EXACT, 4, Move(SQ_A1, SQ_A2), 0);
    }

    const std::set<Key> storedSet(stored.begin(), stored.end());

    // Every probe of a key that was never written must miss. A false hit here
    // is exactly the bug the XOR checksum exists to prevent.
    int falseHits = 0;
    for (int i = 0; i < 200000; ++i) {
        const Key k = rng.rand<Key>();
        if (storedSet.count(k)) continue;
        if (tt.probe(k).is_hit) ++falseHits;
    }

    CHECK(falseHits == 0);
}

TEST_CASE("the payload really is validated by the key") {
    // Two keys that land in the same bucket differ only above the index bits.
    // If the checksum were not part of the validation, one would read the
    // other's payload.
    TranspositionTable tt;
    tt.resize(1);

    const Key a = 0x0000000000000001ULL;
    const Key b = 0xFFFFFFFF00000001ULL;

    tt.store(a, 100, 10, BOUND_EXACT, 5, Move(SQ_A1, SQ_A2), 0);

    CHECK(tt.probe(a).is_hit);
    CHECK_FALSE(tt.probe(b).is_hit);

    tt.store(b, 200, 20, BOUND_EXACT, 5, Move(SQ_H1, SQ_H2), 0);

    const TTData ha = tt.probe(a);
    const TTData hb = tt.probe(b);

    REQUIRE(ha.is_hit);
    REQUIRE(hb.is_hit);
    CHECK(ha.score == 100);
    CHECK(hb.score == 200);
    CHECK(ha.move == Move(SQ_A1, SQ_A2));
    CHECK(hb.move == Move(SQ_H1, SQ_H2));
}

TEST_CASE("mate scores survive the round trip at the ply they are used from") {
    // A mate found five plies from the root is "mate in five from here" to the
    // node that stored it, and must read back as the same distance from that
    // node -- not from the root, which is a different number at every ply the
    // position turns up at.
    TranspositionTable tt;
    tt.resize(1);

    for (int ply = 0; ply < 40; ++ply) {
        CAPTURE(ply);

        const Value mate = mate_in(ply + 3);
        const Key key = 0xABCD0000ULL + Key(ply);

        tt.store(key, mate, VALUE_NONE, BOUND_EXACT, 10, Move::none(), ply);

        const TTData hit = tt.probe(key);
        REQUIRE(hit.is_hit);
        CHECK(score_from_tt(hit.score, ply) == mate);
    }

    // And the same for being mated.
    for (int ply = 0; ply < 40; ++ply) {
        const Value mated = mated_in(ply + 3);
        const Key key = 0xDCBA0000ULL + Key(ply);

        tt.store(key, mated, VALUE_NONE, BOUND_EXACT, 10, Move::none(), ply);
        CHECK(score_from_tt(tt.probe(key).score, ply) == mated);
    }
}

TEST_CASE("ordinary scores are not adjusted") {
    for (Value v : {Value(-2000), Value(-1), VALUE_ZERO, Value(1), Value(2000)})
        for (int ply = 0; ply < 30; ++ply) CHECK(score_from_tt(score_to_tt(v, ply), ply) == v);

    CHECK(score_to_tt(VALUE_NONE, 10) == VALUE_NONE);
    CHECK(score_from_tt(VALUE_NONE, 10) == VALUE_NONE);
}

TEST_CASE("a deeper entry is not displaced by a shallow one") {
    TranspositionTable tt;
    tt.resize(1);

    const Key key = 0xFEEDFACEULL;

    tt.store(key, 100, VALUE_NONE, BOUND_EXACT, 20, Move(SQ_E2, SQ_E4), 0);
    tt.store(key, 200, VALUE_NONE, BOUND_UPPER, 2, Move(SQ_D2, SQ_D4), 0);

    const TTData hit = tt.probe(key);
    REQUIRE(hit.is_hit);
    CHECK(hit.depth == 20);
    CHECK(hit.score == 100);
}

TEST_CASE("an entry with no move keeps the one it had") {
    TranspositionTable tt;
    tt.resize(1);

    const Key key = 0xC0FFEEULL;
    const Move move = Move(SQ_G1, SQ_F3);

    tt.store(key, 50, VALUE_NONE, BOUND_EXACT, 6, move, 0);
    // A fail-low node has no best move to offer, but the stale one is still a
    // useful ordering guess.
    tt.store(key, 40, VALUE_NONE, BOUND_UPPER, 8, Move::none(), 0);

    CHECK(tt.probe(key).move == move);
}

TEST_CASE("clear empties the table and resize keeps it usable") {
    TranspositionTable tt;
    tt.resize(1);

    for (Key k = 1; k < 500; ++k) tt.store(k, 1, VALUE_NONE, BOUND_EXACT, 4, Move::none(), 0);

    CHECK(tt.probe(100).is_hit);
    CHECK(tt.hashfull() > 0);

    tt.clear();
    CHECK_FALSE(tt.probe(100).is_hit);
    CHECK(tt.hashfull() == 0);

    tt.resize(4);
    tt.store(7, 3, VALUE_NONE, BOUND_EXACT, 4, Move::none(), 0);
    CHECK(tt.probe(7).is_hit);
}

TEST_CASE("every move encoding survives storage") {
    // The move is packed into 16 bits of the payload; a shift error would show
    // up only for particular move types.
    TranspositionTable tt;
    tt.resize(4);

    Position pos("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");

    Key k = 1;
    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        tt.store(k, 0, VALUE_NONE, BOUND_EXACT, 1, em.move, 0);
        CAPTURE(em.move.raw());
        CHECK(tt.probe(k).move == em.move);
        ++k;
    }
}
