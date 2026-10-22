// The network evaluation's integer machinery, without a trained net.
//
// Everything here runs on nets built in memory from random weights, so it
// needs no fixture and runs everywhere. What it proves is structural:
//
//  - every SIMD path computes the same bits as the scalar reference;
//  - the incremental accumulator equals a from-scratch refresh after every
//    kind of move, including the ones that touch four squares;
//  - a file that is not exactly the architecture this build expects is
//    refused, not loaded;
//  - the packed training record round-trips.
//
// Whether the integer network agrees with the *float* one the trainer
// produced is `nnue_parity_test`'s question, and needs a fixture.

#include "horizon/nnue.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/packed.h"
#include "horizon/position.h"
#include "horizon/random.h"
#include "horizon/search.h"
#include "horizon/uci.h"

using namespace horizon;
using namespace horizon::nnue;

namespace {

// Positions chosen to reach castling on both wings, en passant, promotions
// with and without capture, and underpromotion within a few random plies.
const char* const FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",
    "4k3/1P6/8/8/8/8/6p1/4K3 w - - 0 1",
    "r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1",
};

// `spread` sets how large the weights are. Small nets keep the accumulators
// inside SCReLU's clamp; large ones push them past both ends of it, which is
// where a vector path that clamps differently would show itself.
std::unique_ptr<Network> random_net(std::uint64_t seed, int spread) {
    PRNG rng(seed);
    auto net = std::make_unique<Network>();
    auto draw = [&](int bound) {
        return std::int16_t(int(rng.rand<std::uint64_t>() % (2 * bound + 1)) - bound);
    };

    for (auto& w : net->ftWeights) w = draw(spread);
    for (auto& b : net->ftBias) b = draw(spread);
    for (auto& w : net->outWeights) w = draw(128);
    net->outBias = draw(20000);
    return net;
}

void install_random(std::uint64_t seed, int spread) {
    install(random_net(seed, spread), NetInfo{"<random>", "", seed});
}

// Every path, on the position as it stands.
std::vector<Value> each_path(const Position& pos) {
    const Simd before = active_simd();
    std::vector<Value> out;
    for (Simd s : supported_paths()) {
        set_simd(s);
        out.push_back(evaluate_full(*network(), pos));
    }
    set_simd(before);
    return out;
}

}  // namespace

TEST_CASE("nnue - the scalar path is always available and is listed first") {
    const auto paths = supported_paths();
    REQUIRE(!paths.empty());
    CHECK(paths.front() == Simd::Scalar);
    MESSAGE("SIMD paths on this machine: " << [&] {
        std::string s;
        for (Simd p : paths) s += std::string(name(p)) + " ";
        return s;
    }());
}

TEST_CASE("nnue - every SIMD path agrees with scalar exactly") {
    // Two weight scales: a small one where most accumulators sit inside the
    // clamp, and a large one where many are pushed past both ends of it.
    for (int spread : {40, 400}) {
        install_random(0xC0FFEE + spread, spread);
        PRNG rng(99);

        for (const char* fen : FENS) {
            Position pos(fen);
            for (int ply = 0; ply < 60; ++ply) {
                const auto values = each_path(pos);
                for (std::size_t i = 1; i < values.size(); ++i)
                    REQUIRE_MESSAGE(values[i] == values[0],
                                    "path " << std::string(name(supported_paths()[i]))
                                            << " gives " << values[i] << ", scalar "
                                            << values[0] << " at " << pos.fen());

                const MoveList<LEGAL> legal(pos);
                if (legal.size() == 0) break;
                pos.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
            }
        }
    }
}

TEST_CASE("nnue - the incremental accumulator equals a full refresh") {
    install_random(7, 60);

    for (Simd path : supported_paths()) {
        set_simd(path);
        PRNG rng(1234);
        int checked = 0, castles = 0, enPassant = 0, promotions = 0;

        for (const char* fen : FENS) {
            // A random walk that also backs up: unmaking and remaking is the
            // case a stack of lazily computed entries can get wrong.
            for (int walk = 0; walk < 20; ++walk) {
                Position pos(fen);
                NnueEval eval;
                eval.reset(pos);

                std::vector<Move> made;
                for (int step = 0; step < 40; ++step) {
                    const MoveList<LEGAL> legal(pos);
                    const auto r = rng.rand<std::uint64_t>();

                    if ((r % 5 == 0 || legal.size() == 0) && !made.empty()) {
                        const Move m = made.back();
                        made.pop_back();
                        if (m == Move::null()) {
                            pos.undo_null_move();
                            eval.on_unmake_null();
                        } else {
                            pos.undo_move(m);
                            eval.on_unmake_move();
                        }
                    } else if (legal.size() == 0) {
                        break;
                    } else if (r % 11 == 0 && !pos.checkers()) {
                        eval.on_null_move();
                        pos.do_null_move();
                        made.push_back(Move::null());
                    } else {
                        const Move m = legal.begin()[(r >> 8) % legal.size()].move;
                        castles += m.type_of() == CASTLING;
                        enPassant += m.type_of() == EN_PASSANT;
                        promotions += m.type_of() == PROMOTION;
                        eval.on_make_move(pos, m);
                        pos.do_move(m);
                        made.push_back(m);
                    }

                    // Not every ply: skipping some is what exercises the lazy
                    // catch-up over several entries at once.
                    if (r % 3 != 0) continue;
                    REQUIRE_MESSAGE(eval.evaluate(pos) == evaluate_full(*network(), pos),
                                    "at " << pos.fen() << " on " << std::string(name(path)));
                    ++checked;
                }
            }
        }

        MESSAGE(std::string(name(path))
                << ": " << checked << " positions, " << castles << " castles, " << enPassant
                << " en passant, " << promotions << " promotions");
        CHECK(castles > 0);
        CHECK(enPassant > 0);
        CHECK(promotions > 0);
    }

    set_simd(best_supported());
}

TEST_CASE("nnue - a search on the network plays legal moves") {
    install_random(11, 60);
    auto driver = search::make_search(search::EvalMode::Nnue);

    for (const char* fen : FENS) {
        Position pos(fen);
        search::Limits limits;
        limits.nodes = 4000;
        driver->clear();
        const Move best = driver->search(pos, limits);
        if (MoveList<LEGAL>(pos).size() == 0) continue;
        CHECK(MoveList<LEGAL>(pos).contains(best));
    }
}

TEST_CASE("nnue - a net that is not this architecture is refused") {
    const std::string path = "nnue_test_net.hnn";
    std::string error;

    auto write = [&](auto&& body) {
        std::ofstream f(path, std::ios::binary);
        body(f);
    };
    auto header = [](std::ofstream& f, std::uint32_t hidden, std::uint32_t desc) {
        f.write("HZNN", 4);
        const std::uint32_t h[8] = {1, FEATURES, hidden, 1, QA, QB, SCALE, desc};
        f.write(reinterpret_cast<const char*>(h), sizeof(h));
    };
    auto payload = [](std::ofstream& f, const Network& n) {
        f.write(reinterpret_cast<const char*>(n.ftWeights), sizeof(n.ftWeights));
        f.write(reinterpret_cast<const char*>(n.ftBias), sizeof(n.ftBias));
        f.write(reinterpret_cast<const char*>(n.outWeights), sizeof(n.outWeights));
        f.write(reinterpret_cast<const char*>(&n.outBias), sizeof(n.outBias));
    };

    const auto net = random_net(5, 50);

    SUBCASE("a well-formed file loads and round-trips") {
        write([&](std::ofstream& f) {
            header(f, HIDDEN, 3);
            f.write("abc", 3);
            payload(f, *net);
        });
        REQUIRE(load(path, error));
        CHECK(info().description == "abc");
        const Position pos(FENS[1]);
        const Value fromFile = evaluate_full(*network(), pos);
        CHECK(fromFile == evaluate_full(*net, pos));
    }

    SUBCASE("wrong hidden size") {
        write([&](std::ofstream& f) {
            header(f, 1024, 0);
            payload(f, *net);
        });
        CHECK_FALSE(load(path, error));
        CHECK(error.find("hidden") != std::string::npos);
    }

    SUBCASE("truncated") {
        write([&](std::ofstream& f) { header(f, HIDDEN, 0); });
        CHECK_FALSE(load(path, error));
    }

    SUBCASE("trailing bytes") {
        write([&](std::ofstream& f) {
            header(f, HIDDEN, 0);
            payload(f, *net);
            f.write("x", 1);
        });
        CHECK_FALSE(load(path, error));
    }

    SUBCASE("an output weight that would overflow the int16 product") {
        auto bad = random_net(5, 50);
        bad->outWeights[17] = 200;
        write([&](std::ofstream& f) {
            header(f, HIDDEN, 0);
            payload(f, *bad);
        });
        CHECK_FALSE(load(path, error));
        CHECK(error.find("overflow") != std::string::npos);
    }

    std::remove(path.c_str());
}

TEST_CASE("packed - records round-trip through random games") {
    PRNG rng(42);
    int checked = 0;

    for (const char* fen : FENS) {
        Position pos(fen);
        for (int ply = 0; ply < 80; ++ply) {
            const PackedPosition rec = pack(pos, -123, PACKED_DRAW);

            for (Square s = SQ_A1; s <= SQ_H8; ++s)
                REQUIRE(packed_piece_on(rec, s) == pos.piece_on(s));
            CHECK(rec.stm == pos.side_to_move());
            CHECK(rec.score == -123);

            // Placement and side to move survive; castling and en passant
            // are deliberately not in the record.
            const std::string a = pos.fen(), b = unpack_fen(rec);
            CHECK(a.substr(0, a.find(' ') + 2) == b.substr(0, b.find(' ') + 2));

            ++checked;
            const MoveList<LEGAL> legal(pos);
            if (legal.size() == 0) break;
            pos.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
        }
    }

    CHECK(checked > 200);
}

TEST_CASE("packed - scores beyond int16 are clamped, not wrapped") {
    const Position pos;
    CHECK(pack(pos, 100000, PACKED_WHITE_WIN).score == 32767);
    CHECK(pack(pos, -100000, PACKED_BLACK_WIN).score == -32767);
}

// The Lichess database has analysis-board positions with up to 63 pieces.
// The record has room for 32, and packing one with more wrote past the end
// of the struct; 11,639 of them reached data/lichess.bin before this test.
TEST_CASE("packed - `horizon pack` refuses a position with more than 32 pieces") {
    const std::string in = "nnue_test_pack.txt", bin = "nnue_test_pack.bin";
    {
        std::ofstream f(in);
        f << "rnbqkbnr/pppppppp/8/8/4Q3/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1 ; 900 ; -\n"
          << "rnbqkbnr/pppppppp/QQQQQQQQ/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1 ; 3000 ; -\n"
          << "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1 ; 30 ; -\n";
    }

    std::ostringstream out;
    CHECK(uci::run_command({"pack", "--in", in, "--out", bin}, out) == 0);
    CHECK(out.str().find("more than 32 pieces 2") != std::string::npos);

    std::ifstream f(bin, std::ios::binary | std::ios::ate);
    CHECK(f.tellg() == std::streamoff(sizeof(PackedPosition)));
    f.close();

    std::remove(in.c_str());
    std::remove(bin.c_str());
}
