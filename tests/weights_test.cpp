// The Texel weight registry.
//
// Everything here is about the one thing a tuner cannot detect for itself:
// whether the numbers it is moving are the numbers the evaluation is
// reading. A tuner fitting a stale table converges beautifully on nothing,
// reports a falling error the whole way, and produces values that fail their
// SPRT for no visible reason -- which is a week.
//
// In a build without HORIZON_TEXEL the tables are compile-time constants and
// there is nothing here to test; the guarantee that matters for that build
// is that it evaluates identically, and the bench node count is what says
// so.

#include "horizon/weights.h"

#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "horizon/eval.h"
#include "horizon/position.h"
#include "horizon/random.h"

#include "psqt.h"
#include "terms.h"

using namespace horizon;

TEST_CASE("the weight registry is empty unless this is a tuning build") {
    // Not a tautology: it is the assertion that a release binary carries no
    // mutable evaluation state at all, which is the whole point of putting
    // the tables behind a macro rather than simply making them variables.
    if constexpr (!weights::TUNING) {
        CHECK(weights::registry().empty());
    } else {
        CHECK(!weights::registry().empty());
    }
}

#ifdef HORIZON_TEXEL

namespace {

const char* const FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "r1bq1rk1/pp2ppbp/2np2p1/2n5/2P1P3/2N1BP2/PP1QN1PP/R3KB1R b KQ - 3 10",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1",
    "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19",

    // A passed pawn, which none of the above has -- the first version of
    // this set did not, and the test correctly reported the passed-pawn
    // curve as unreachable.
    "4k3/8/8/3P4/8/8/8/R3K3 w - - 0 1",
};

// Which piece a piece-square table belongs to, by its name. The registry
// carries the name the header declared, so this is the one place the two
// have to agree -- and a table renamed without this being updated fails
// loudly rather than being skipped.
PieceType piece_type_of(const std::string& name) {
    const std::pair<const char*, PieceType> kinds[] = {
        {"Pawn", PAWN}, {"Knight", KNIGHT}, {"Bishop", BISHOP},
        {"Rook", ROOK}, {"Queen", QUEEN},   {"King", KING},
    };
    for (const auto& [prefix, pt] : kinds)
        if (name.starts_with(prefix)) return pt;
    return NO_PIECE_TYPE;
}

// Every table's values, so a test can put them back exactly.
std::vector<std::vector<Value>> snapshot() {
    std::vector<std::vector<Value>> saved;
    for (const weights::Table& table : weights::registry())
        saved.emplace_back(table.values, table.values + table.count);
    return saved;
}

void restore(const std::vector<std::vector<Value>>& saved) {
    auto& registry = weights::registry();
    for (std::size_t t = 0; t < registry.size(); ++t)
        for (int i = 0; i < registry[t].count; ++i) registry[t].values[i] = saved[t][i];
    weights::rebuild();
}

}  // namespace

TEST_CASE("the registry holds every table, measured rather than declared") {
    const auto& registry = weights::registry();

    int total = 0;
    for (const weights::Table& table : registry) {
        CAPTURE(table.name);
        CHECK(table.count > 0);
        CHECK(table.values != nullptr);
        CHECK((table.stride == 2 || table.stride == 8));
        total += table.count;
    }

    // Twelve piece-square tables of 64, four mobility curves, and four
    // rank-indexed curves, all of them pairs.
    const int psqt = 12 * 64;
    const int mobility = 2 * (9 + 14 + 15 + 28);
    const int curves = 2 * 4 * RANK_NB;

    CHECK(registry.size() == 20);
    CHECK(total == psqt + mobility + curves);
}

TEST_CASE("a targeted rebuild agrees with a full one") {
    // The tuner perturbs one integer at a time and rebuilds only what that
    // integer feeds, because rebuilding all 768 piece-square entries a
    // million times over is the difference between a minute and an
    // afternoon. If the two disagree, every coefficient it measures is
    // wrong -- and it is wrong quietly, because the numbers still look like
    // numbers.
    const auto saved = snapshot();
    auto& registry = weights::registry();
    PRNG rng(4242ULL);

    for (int trial = 0; trial < 400; ++trial) {
        const int t = int(rng.rand<std::uint64_t>() % registry.size());
        const int i = int(rng.rand<std::uint64_t>() % std::uint64_t(registry[t].count));
        const Value delta = Value(int(rng.rand<std::uint64_t>() % 101) - 50);

        registry[t].values[i] += delta;
        weights::rebuild(registry[t], i);
        const auto targeted = psqt::detail::Tables;

        weights::rebuild();
        const auto full = psqt::detail::Tables;

        bool same = true;
        for (int pc = 0; pc < PIECE_NB && same; ++pc)
            for (int s = 0; s < SQUARE_NB; ++s)
                if (!(targeted.value[pc][s] == full.value[pc][s])) {
                    CAPTURE(registry[t].name);
                    CAPTURE(i);
                    CAPTURE(pc);
                    CAPTURE(s);
                    same = false;
                    break;
                }

        REQUIRE(same);

        registry[t].values[i] -= delta;
        weights::rebuild(registry[t], i);
    }

    restore(saved);
}

TEST_CASE("every piece-square weight reaches the lookup the evaluation reads") {
    // The stale-derived-state test, and the reason it asserts on the table
    // rather than on positions.
    //
    // The piece-square tables are the evaluation's only derived state: the
    // literals are written rank 8 first and are flipped, mirrored and
    // negated into a per-piece lookup, and that lookup is what `value()`
    // returns. A weight that is registered but does not reach the lookup
    // moves nothing, the tuner measures a coefficient of zero, and it
    // quietly never tunes that square again.
    //
    // Trying to catch that by evaluating positions would need a position
    // with each piece on each of 64 squares, and a square nothing happened
    // to cover would pass by being untested -- which is precisely the
    // failure being looked for (D31).
    const auto saved = snapshot();
    auto& registry = weights::registry();

    for (weights::Table& table : registry) {
        if (table.stride != 8) continue;  // not a piece-square table

        for (int index = 0; index < table.count; ++index) {
            CAPTURE(table.name);
            CAPTURE(index);

            // The literal is written rank 8 first; squares are numbered
            // rank 1 first.
            const Square square = Square((7 - index / 8) * 8 + index % 8);
            const Square mirrored = Square(square ^ 56);

            const bool midgame = table.name.ends_with("Mg");
            const PieceType pt = piece_type_of(table.name);
            REQUIRE(pt != NO_PIECE_TYPE);

            const Piece white = make_piece(WHITE, pt);
            const Piece black = make_piece(BLACK, pt);

            const Score whiteBefore = psqt::value(white, square);
            const Score blackBefore = psqt::value(black, mirrored);

            table.values[index] += 100;
            weights::rebuild();

            const Score whiteAfter = psqt::value(white, square);
            const Score blackAfter = psqt::value(black, mirrored);

            // White gains it on its square; Black loses it on the mirror,
            // because every score is from White's point of view.
            CHECK((midgame ? whiteAfter.mg - whiteBefore.mg : whiteAfter.eg - whiteBefore.eg) ==
                  100);
            CHECK((midgame ? blackAfter.mg - blackBefore.mg : blackAfter.eg - blackBefore.eg) ==
                  -100);

            // And the other half is untouched, which is what says the mg and
            // eg tables have not been crossed.
            CHECK((midgame ? whiteAfter.eg : whiteAfter.mg) ==
                  (midgame ? whiteBefore.eg : whiteBefore.mg));

            table.values[index] -= 100;
            weights::rebuild();
        }
    }

    restore(saved);
}

TEST_CASE("every term curve reaches the evaluation") {
    // The curves have nothing derived from them -- the evaluation indexes
    // them where they stand -- so the question is only whether each table is
    // read at all. A table nobody reads is dead weight the tuner would spend
    // a run fitting.
    const auto saved = snapshot();
    auto& registry = weights::registry();

    ClassicEval eval;
    std::vector<Position> positions;
    for (const char* fen : FENS) positions.emplace_back(fen);

    for (weights::Table& table : registry) {
        if (table.stride == 8) continue;  // piece-square tables, covered above
        CAPTURE(table.name);

        std::vector<Value> before;
        for (const Position& pos : positions) before.push_back(eval.evaluate(pos));

        // A ramp rather than a constant, and both halves rather than one.
        //
        // The evaluation is White's side minus Black's, so adding the same
        // amount to every entry of a mobility curve cancels exactly whenever
        // the two sides have the same number of that piece -- which is most
        // positions. The first version of this test did that and reported
        // that four of the curves were unreachable, which they are not.
        for (int i = 0; i < table.count; ++i) table.values[i] += 100 * (i + 1);
        weights::rebuild();

        bool moved = false;
        for (std::size_t p = 0; p < positions.size(); ++p)
            if (eval.evaluate(positions[p]) != before[p]) moved = true;

        for (int i = 0; i < table.count; ++i) table.values[i] -= 100 * (i + 1);
        weights::rebuild();

        CHECK(moved);
    }

    restore(saved);
}

TEST_CASE("the pawn hash table is bypassed while the weights can move") {
    // A cache keyed on the pawn structure is exactly wrong when the score a
    // structure is worth can change: the key still matches and the answer is
    // stale. This is the one place where a correct optimisation becomes a
    // correctness bug purely because of a build flag.
    const auto saved = snapshot();
    auto& registry = weights::registry();

    ClassicEval eval;

    // One passed pawn, and a rook so the phase is neither extreme.
    Position pos("4k3/8/8/3P4/8/8/8/R3K3 w - - 0 1");

    const Value before = eval.evaluate(pos);  // warms whatever cache exists

    weights::Table* passed = nullptr;
    for (weights::Table& table : registry)
        if (table.name == "PassedPawn") passed = &table;
    REQUIRE(passed != nullptr);

    // Both halves of every rank, so the change cannot be hidden by the
    // phase or by which rank the pawn happens to be on.
    for (int i = 0; i < passed->count; ++i) passed->values[i] += 300;
    weights::rebuild();

    CHECK(eval.evaluate(pos) != before);

    restore(saved);
    CHECK(eval.evaluate(pos) == before);
}

TEST_CASE("restoring the weights restores the evaluation exactly") {
    // The tuner perturbs and restores millions of times. A restore that is
    // not exact drifts, and the drift is indistinguishable from the thing
    // being measured.
    const auto saved = snapshot();
    auto& registry = weights::registry();

    ClassicEval eval;
    Position pos(FENS[1]);
    const Value before = eval.evaluate(pos);

    PRNG rng(99ULL);
    for (int trial = 0; trial < 2000; ++trial) {
        const int t = int(rng.rand<std::uint64_t>() % registry.size());
        const int i = int(rng.rand<std::uint64_t>() % std::uint64_t(registry[t].count));

        const Value original = registry[t].values[i];
        registry[t].values[i] = Value(original + 24);
        weights::rebuild(registry[t], i);
        (void)eval.evaluate(pos);

        registry[t].values[i] = original;
        weights::rebuild(registry[t], i);
    }

    CHECK(eval.evaluate(pos) == before);
    restore(saved);
}

#endif  // HORIZON_TEXEL
