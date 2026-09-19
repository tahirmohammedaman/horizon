// The gate for every core change.
//
// Counts come from the standard published suites (CPW positions 1-6 and the
// TalkChess edge-case collection). Each position is run twice, with the perft
// hash table off and on: agreement between the two is a separate assertion
// from the counts matching, and it is what says the Zobrist key really is a
// function of the position rather than of the path taken to it.

#include "horizon/perft.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/position.h"

using namespace horizon;

namespace {

struct PerftCase {
    const char* fen;
    std::vector<std::uint64_t> counts;  // depth 1, 2, 3, ...
    const char* note;
};

void check_perft(const PerftCase& c) {
    CAPTURE(std::string(c.fen));
    CAPTURE(std::string(c.note));

    Position pos(c.fen);

    // The FEN we emit must parse back to the same position, or every count
    // below is being computed for something other than what was asked for.
    CHECK(Position(pos.fen()).key() == pos.key());

    for (std::size_t i = 0; i < c.counts.size(); ++i) {
        const int depth = int(i) + 1;
        CAPTURE(depth);

        const std::uint64_t plain = perft(pos, depth);
        CHECK(plain == c.counts[i]);

        PerftTable table(16);
        const std::uint64_t hashed = perft(pos, depth, &table);
        CHECK(hashed == c.counts[i]);
    }
}

// CPW positions 1-6. These between them cover castling, promotion, en
// passant, pins, discovered checks and the usual ways of getting each wrong.
const PerftCase CPW_CASES[] = {
    {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
     {20, 400, 8902, 197281, 4865609},
     "startpos"},

    {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
     {48, 2039, 97862, 4085603},
     "Kiwipete"},

    {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
     {14, 191, 2812, 43238, 674624, 11030083},
     "CPW 3 - rook endgame, en passant heavy"},

    {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
     {6, 264, 9467, 422333},
     "CPW 4 - promotions and pins"},

    {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
     {6, 264, 9467, 422333},
     "CPW 4 mirrored - must match the position above exactly"},

    {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
     {44, 1486, 62379, 2103487},
     "CPW 5"},

    {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
     {46, 2079, 89890, 3894594},
     "CPW 6"},
};

// The TalkChess collection. Each entry documents exactly one depth, and that
// is the depth used here -- the intermediate counts are not published, and
// inventing them would mean testing against this engine's own opinion.
// tests/movegen_test.cpp covers the shallow depths independently instead.
struct EdgeCase {
    const char* fen;
    int depth;
    std::uint64_t nodes;
    const char* note;
};

const EdgeCase EDGE_CASES[] = {
    {"3k4/3p4/8/K1P4r/8/8/8/8 b - - 0 1", 6, 1134888,
     "en passant capture would expose the white king along rank 5"},

    {"8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1", 6, 1015133,
     "en passant capture would expose the white king along the diagonal"},

    {"8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1", 6, 1440467, "en passant capture gives check"},

    {"5k2/8/8/8/8/8/8/4K2R w K - 0 1", 6, 661072, "short castling gives check"},

    {"3k4/8/8/8/8/8/8/R3K3 w Q - 0 1", 6, 803711, "long castling gives check"},

    {"r3k2r/1b4bq/8/8/8/8/7B/R3K2R w KQkq - 0 1", 4, 1274206, "castling rights on both sides"},

    {"r3k2r/8/3Q4/8/8/5q2/8/R3K2R b KQkq - 0 1", 4, 1720476,
     "castling prevented by attacks on the king path"},

    {"2K2r2/4P3/8/8/8/8/8/3k4 w - - 0 1", 6, 3821001, "promotion out of check"},

    {"8/8/1P2K3/8/2n5/1q6/8/5k2 b - - 0 1", 5, 1004658, "discovered check"},

    {"4k3/1P6/8/8/8/8/K7/8 w - - 0 1", 6, 217342, "promotion gives check"},

    {"8/P1k5/K7/8/8/8/8/8 w - - 0 1", 6, 92683, "underpromotion gives check"},

    {"K1k5/8/P7/8/8/8/8/8 w - - 0 1", 6, 2217, "self stalemate"},

    {"8/k1P5/8/1K6/8/8/8/8 w - - 0 1", 7, 567584, "stalemate and checkmate"},

    {"8/8/2k5/5q2/5n2/8/5K2/8 b - - 0 1", 4, 23527, "double check"},
};

}  // namespace

TEST_CASE("perft - CPW positions 1-6") {
    for (const PerftCase& c : CPW_CASES) check_perft(c);
}

TEST_CASE("perft - en passant, castling and promotion edge cases") {
    for (const EdgeCase& c : EDGE_CASES) {
        CAPTURE(std::string(c.fen));
        CAPTURE(std::string(c.note));
        CAPTURE(c.depth);

        Position pos(c.fen);
        CHECK(Position(pos.fen()).key() == pos.key());

        CHECK(perft(pos, c.depth) == c.nodes);

        PerftTable table(16);
        CHECK(perft(pos, c.depth, &table) == c.nodes);
    }
}

TEST_CASE("perft divide sums to the total") {
    Position pos("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");

    const auto divided = perft_divide(pos, 3);
    CHECK(divided.size() == 48);

    std::uint64_t total = 0;
    for (const auto& d : divided) total += d.nodes;
    CHECK(total == 97862);
}

// Kicked off the default run because they take minutes rather than seconds.
// Run with `horizon_tests --no-skip` before trusting a movegen change.
TEST_CASE("perft - deep" * doctest::skip()) {
    check_perft({"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
                 {20, 400, 8902, 197281, 4865609, 119060324, 3195901860},
                 "startpos to depth 7"});

    check_perft({"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
                 {48, 2039, 97862, 4085603, 193690690},
                 "Kiwipete to depth 5"});

    check_perft({"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
                 {6, 264, 9467, 422333, 15833292},
                 "CPW 4 to depth 5"});

    check_perft({"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
                 {44, 1486, 62379, 2103487, 89941194},
                 "CPW 5 to depth 5"});

    check_perft({"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
                 {46, 2079, 89890, 3894594, 164075551},
                 "CPW 6 to depth 5"});
}
