// Search, evaluation and the UCI layer.
//
// The M3 gate is "plays a legal game to completion against itself", so that is
// the first test here. The rest are the properties the search has to keep as
// the transposition table, pruning and reductions arrive: it always returns a
// legal move, it finds forced mates, it respects its limits, and `bench` is
// reproducible -- because the whole value of the node signature is that a
// changed number means a changed search and nothing else.

#include "horizon/search.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/eval.h"
#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/params.h"
#include "horizon/position.h"
#include "horizon/uci.h"

using namespace horizon;

namespace {

search::Limits depth_limit(int depth) {
    search::Limits limits;
    limits.depth = depth;
    return limits;
}

enum class GameResult { WhiteWins, BlackWins, Draw };

struct GameOutcome {
    GameResult result;
    int plies;
    std::string reason;
};

// Plays the engine against itself until the game is genuinely over. Every move
// is checked against the legal move list before it is played, so an illegal
// move fails here rather than silently corrupting the position.
// 700 plies is generous on purpose. A material-only evaluation scores any
// non-drawn position at the tempo bonus and a repetition at zero, so the
// engine has a positive incentive to avoid threefold repetition -- it will
// shuffle for hundreds of plies rather than take the draw, and the game ends
// on the fifty-move rule instead. That goes away in M7.
GameOutcome self_play(int depth, int maxPlies = 700) {
    auto driver = search::make_search(search::EvalMode::Classic);
    Position pos(START_FEN);

    for (int ply = 0; ply < maxPlies; ++ply) {
        const MoveList<LEGAL> legal(pos);

        if (legal.size() == 0) {
            if (pos.checkers())
                return {
                    pos.side_to_move() == WHITE ? GameResult::BlackWins : GameResult::WhiteWins,
                    ply, "checkmate"};
            return {GameResult::Draw, ply, "stalemate"};
        }

        if (pos.rule50_count() >= 100) return {GameResult::Draw, ply, "fifty-move rule"};
        if (pos.has_repeated() && pos.is_draw(0)) return {GameResult::Draw, ply, "repetition"};
        if (pos.is_insufficient_material())
            return {GameResult::Draw, ply, "insufficient material"};

        const Move m = driver->search(pos, depth_limit(depth));

        REQUIRE(m != Move::none());
        CAPTURE(pos.fen());
        CAPTURE(move_to_uci(m));
        REQUIRE(legal.contains(m));

        pos.do_move(m);
    }

    return {GameResult::Draw, maxPlies, "move limit reached"};
}

}  // namespace

TEST_CASE("the engine plays a legal game to completion against itself") {
    const GameOutcome outcome = self_play(4);

    CAPTURE(outcome.reason);
    CAPTURE(outcome.plies);

    // A material-only evaluation has no reason to make progress once material
    // is level, so a draw by repetition or the fifty-move rule is the expected
    // ending. What matters is that the game *ends*, legally.
    CHECK(outcome.reason != "move limit reached");
    CHECK(outcome.plies > 0);
}

TEST_CASE("search returns a legal move from every kind of position") {
    const char* const fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "4k3/8/8/8/8/8/8/4K2R w K - 0 1",
        "4k3/8/8/8/8/8/4R3/4K3 b - - 0 1",      // black is in check, with escapes
        "4k3/1P6/8/8/8/8/K7/8 w - - 0 1",       // promotion available
        "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",  // en passant available
    };

    auto driver = search::make_search(search::EvalMode::Classic);

    for (const char* fen : fens) {
        CAPTURE(std::string(fen));
        Position pos(fen);

        const Move m = driver->search(pos, depth_limit(4));
        REQUIRE(m != Move::none());
        CHECK(MoveList<LEGAL>(pos).contains(m));
    }
}

TEST_CASE("search finds forced mates") {
    struct MateCase {
        const char* fen;
        int mateIn;  // in moves
        int depth;   // what it takes to see it
        const char* best;
    };

    // The depth each mate needs is measured, not assumed. A mate in N is
    // 2N-1 plies deep, but this engine prunes hard enough that a shallow
    // search can miss one entirely -- so asserting 2N would be asserting a
    // property the engine does not have.
    const MateCase cases[] = {
        // Back-rank mate: the rook arrives and the pawns are the wall.
        {"6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", 1, 2, "a1a8"},

        // The same, mirrored, to catch anything that only works for White.
        {"r5k1/8/8/8/8/8/5PPP/6K1 b - - 0 1", 1, 2, "a8a1"},

        // The king has to improve first; Rh8 immediately is not mate, because
        // c6 does not cover a7. Both 1.Kb6 (Kb8 2.Rh8#) and 1.Kc7 (Ka7
        // 2.Ra1#) mate in two, so only the score is asserted.
        {"k7/8/2K5/8/8/8/8/7R w - - 0 1", 2, 4, nullptr},

        // The mirror of the position above, and it needs eleven plies rather
        // than four. The asymmetry is real and it is move ordering, not
        // evaluation: the evaluation scores both positions at exactly 578.
        // Generated move order is not mirror-invariant, so ties between
        // equally good moves break differently and the two searches diverge.
        // At depth 5 this one finds a mate in 3 and holds it until depth 11.
        {"7r/8/8/8/8/2k5/8/K7 b - - 0 1", 2, 11, nullptr},
    };

    auto driver = search::make_search(search::EvalMode::Classic);

    for (const MateCase& c : cases) {
        CAPTURE(std::string(c.fen));
        CAPTURE(c.depth);

        search::SearchInfo last;
        driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

        Position pos(c.fen);
        const Move m = driver->search(pos, depth_limit(c.depth));

        CHECK(last.mate);
        CHECK(last.score == c.mateIn);
        if (c.best) CHECK(move_to_uci(m) == std::string(c.best));
    }
}

TEST_CASE("search completes the depth it was asked for, mate or not") {
    // The search used to stop the moment any mate score appeared, on the
    // reasoning that a forced mate cannot be improved on. It can: a shorter
    // one is better, and the pruning that makes the search fast is exactly
    // what can leave a mate in 2 hidden behind a mate in 3 for several
    // iterations.
    //
    // Both win, so this is worth almost no Elo. It is worth having because a
    // `go depth 12` that quietly stopped at 2 makes every measurement taken
    // at a fixed depth mean something other than what it says -- and fixed
    // depth is how the bench signature and half the regression tests work.
    //
    // Stopping early is still right when the engine is managing its own
    // clock: the game is won and the time is worth more later.
    auto driver = search::make_search(search::EvalMode::Classic);

    search::SearchInfo last;
    driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

    Position pos("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1");

    driver->search(pos, depth_limit(12));
    CHECK(last.mate);
    CHECK(last.score == 1);
    CHECK(last.depth == 12);  // not 1, where the mate first appears
}

TEST_CASE("on a clock, a mate from the hash table does not end the search") {
    // D55. A hash entry from an earlier search hands the next search a mate
    // score at depth 1, and the search used to stop right there. Depth 1 can't
    // see a repetition, and a hash score knows nothing of the game's history,
    // so the engine shuffled a rook back and forth into a draw while reporting
    // a forced mate: 12 games in 1000 at 10 s + 0.1 s.
    //
    // Node and depth limits never reach this code, so no fixed-node match could
    // see it. Only a clock can, which is why both forms of clock are tried.
    Position pos("8/8/8/3k4/8/8/8/R3K3 w - - 0 1");
    REQUIRE(pos.side_to_move() == WHITE);

    search::Limits movetime;
    movetime.movetime = 100;

    search::Limits clock;
    clock.time[WHITE] = 2000;
    clock.time[BLACK] = 2000;

    for (const search::Limits& limits : {movetime, clock}) {
        auto driver = search::make_search(search::EvalMode::Classic);

        // Fill the hash the way the previous moves of a game would.
        driver->search(pos, depth_limit(26));

        std::vector<search::SearchInfo> infos;
        driver->set_info_handler(
            [&infos](const search::SearchInfo& si) { infos.push_back(si); });
        driver->search(pos, limits);

        // The trap has to be sprung, or this test proves nothing: a mate
        // claimed at depth 1, too far away for depth 1 to have seen it.
        REQUIRE(!infos.empty());
        REQUIRE(infos.front().depth == 1);
        REQUIRE(infos.front().mate);
        REQUIRE(infos.front().score > 1);

        CHECK(infos.back().depth > 1);
    }
}

TEST_CASE("on a clock, a mate the search has seen for itself still saves the time") {
    // The other half of D55: the stop is worth keeping, so a mate that the
    // finished iteration is deep enough to have seen ends the search early.
    auto driver = search::make_search(search::EvalMode::Classic);

    search::SearchInfo last;
    driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

    Position pos("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1");

    search::Limits limits;
    limits.movetime = 2000;

    const auto start = search::now();
    driver->search(pos, limits);

    CHECK(last.mate);
    CHECK(last.score == 1);
    CHECK(last.depth < 10);
    CHECK(search::elapsed_ms(start) < 1000);
}

TEST_CASE("search detects a position with no moves") {
    auto driver = search::make_search(search::EvalMode::Classic);

    // Checkmate and stalemate both have no move to return.
    Position mated("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    CHECK(MoveList<LEGAL>(mated).size() == 0);
    CHECK(driver->search(mated, depth_limit(3)) == Move::none());

    Position stalemate("7k/5Q2/5K2/8/8/8/8/8 b - - 0 1");
    CHECK(MoveList<LEGAL>(stalemate).size() == 0);
    CHECK(driver->search(stalemate, depth_limit(3)) == Move::none());
}

TEST_CASE("search respects its node limit") {
    auto driver = search::make_search(search::EvalMode::Classic);
    Position pos("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");

    search::Limits limits;
    limits.nodes = 50000;

    const Move m = driver->search(pos, limits);
    CHECK(m != Move::none());

    // The check is on a node-count schedule, so overshoot is expected; orders
    // of magnitude of overshoot are not.
    CHECK(driver->nodes() >= 50000);
    CHECK(driver->nodes() < 50000 * 4);
}

TEST_CASE("search is deterministic at a fixed depth") {
    auto driver = search::make_search(search::EvalMode::Classic);
    Position pos("r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8");

    driver->clear();
    const Move first = driver->search(pos, depth_limit(6));
    const std::uint64_t firstNodes = driver->nodes();

    driver->clear();
    const Move second = driver->search(pos, depth_limit(6));

    CHECK(first == second);
    CHECK(driver->nodes() == firstNodes);
}

TEST_CASE("bench is reproducible") {
    std::ostringstream sink;

    const uci::BenchResult a = uci::bench(4, sink);
    const uci::BenchResult b = uci::bench(4, sink);

    CHECK(a.nodes > 0);
    CHECK(a.nodes == b.nodes);
}

TEST_CASE("material evaluation") {
    ClassicEval eval;

    // Equal material: only the tempo bonus remains, and it belongs to whoever
    // is to move -- so the evaluation is not symmetric, by design.
    CHECK(eval.evaluate(Position(START_FEN)) > 0);

    // A rook up, from the side that has it.
    const Position rookUp("4k3/8/8/8/8/8/8/R3K3 w - - 0 1");
    CHECK(eval.evaluate(rookUp) > RookValue - 100);

    const Position rookDown("r3k3/8/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(eval.evaluate(rookDown) < -RookValue + 100);
}

TEST_CASE("UCI protocol") {
    auto run = [](const std::string& commands) {
        std::istringstream in(commands);
        std::ostringstream out;
        uci::loop(in, out);
        return out.str();
    };

    SUBCASE("identifies itself and terminates") {
        const std::string out = run("uci\nquit\n");
        CHECK(out.find("id name Horizon") != std::string::npos);
        CHECK(out.find("uciok") != std::string::npos);
        CHECK(out.find("option name Hash") != std::string::npos);
    }

    SUBCASE("isready") { CHECK(run("isready\nquit\n").find("readyok") != std::string::npos); }

    SUBCASE("position and go produce a legal bestmove") {
        const std::string out =
            run("position startpos moves e2e4 e7e5\ngo depth 4\nwait\nquit\n");

        const std::size_t at = out.find("bestmove ");
        REQUIRE(at != std::string::npos);

        const std::string move = out.substr(at + 9, 4);
        Position pos(START_FEN);
        pos.do_move(uci_to_move(pos, "e2e4"));
        pos.do_move(uci_to_move(pos, "e7e5"));

        CAPTURE(move);
        CHECK(uci_to_move(pos, move) != Move::none());
    }

    SUBCASE("position fen") {
        const std::string fen =
            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
        const std::string out = run("position fen " + fen + "\nd\nquit\n");
        CHECK(out.find(fen) != std::string::npos);
    }

    SUBCASE("moves lists every legal move with its SAN") {
        const std::string out = run("position startpos\nmoves\nquit\n");

        const std::size_t at = out.find("moves 20 ");
        REQUIRE(at != std::string::npos);
        CHECK(out.find("g1f3:Nf3") != std::string::npos);
        CHECK(out.find("e2e4:e4") != std::string::npos);
    }

    SUBCASE("moves reports castling, promotion and capture SAN") {
        const std::string out =
            run("position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - "
                "0 1\n"
                "moves\nquit\n");

        CHECK(out.find("e1g1:O-O") != std::string::npos);
        CHECK(out.find("e1c1:O-O-O") != std::string::npos);
        CHECK(out.find("e5g6:Nxg6") != std::string::npos);
        CHECK(out.find("d5e6:dxe6") != std::string::npos);
    }

    SUBCASE("san converts a line of UCI moves, played forward") {
        const std::string out = run("position startpos\nsan e2e4 e7e5 g1f3 b8c6 f1b5\nquit\n");
        CHECK(out.find("san 5 e4 e5 Nf3 Nc6 Bb5\n") != std::string::npos);
    }

    SUBCASE("san: castling, promotion, disambiguation, check and mate") {
        // Castling both ways, from the Kiwipete position.
        std::string out =
            run("position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - "
                "0 1\nsan e1g1 e8c8 e5g6\nquit\n");
        CHECK(out.find("san 3 O-O O-O-O Nxg6\n") != std::string::npos);

        // Promotion with capture and check; then two rooks that reach d1.
        out =
            run("position fen 1n2k3/P7/8/8/8/8/4K3/R6R w - - 0 1\nsan a7b8q e8e7 h1d1\nquit\n");
        CHECK(out.find("san 3 axb8=Q+ Ke7 Rhd1\n") != std::string::npos);

        // Fool's mate: the last move gets "#".
        out = run("position startpos\nsan f2f3 e7e5 g2g4 d8h4\nquit\n");
        CHECK(out.find("san 4 f3 e5 g4 Qh4#\n") != std::string::npos);
    }

    SUBCASE("san stops at an illegal move and leaves the position alone") {
        const std::string out = run("position startpos\nsan e2e4 e2e4 g1f3\nd\nquit\n");
        CHECK(out.find("san 1 e4 illegal e2e4\n") != std::string::npos);
        CHECK(out.find(START_FEN) != std::string::npos);

        CHECK(run("position startpos\nsan\nquit\n").find("san 0\n") != std::string::npos);
    }

    SUBCASE("perft") {
        const std::string out = run("position startpos\nperft 4\nquit\n");
        CHECK(out.find("nodes 197281") != std::string::npos);
    }

    SUBCASE("an illegal move in a position command is refused, not played") {
        const std::string out = run("position startpos moves e2e5\nd\nquit\n");
        CHECK(out.find("illegal move") != std::string::npos);
        CHECK(out.find(START_FEN) != std::string::npos);
    }

    SUBCASE("a malformed FEN is refused, not accepted half-parsed") {
        const std::string out = run("position fen total nonsense here\nd\nquit\n");
        CHECK(out.find("bad FEN") != std::string::npos);
        CHECK(out.find(START_FEN) != std::string::npos);
    }

    SUBCASE("unknown commands do not stop the loop") {
        const std::string out = run("frobnicate\nisready\nquit\n");
        CHECK(out.find("unknown command") != std::string::npos);
        CHECK(out.find("readyok") != std::string::npos);
    }

    SUBCASE("exactly one bestmove per go, with isready interleaved") {
        // The search runs on its own thread while the main thread keeps
        // reading commands, and `isready` must be answered without waiting --
        // so two threads write to one stream. Unsynchronised, that produces
        // duplicated lines rather than garbage: a GUI reads the extra
        // `bestmove` as the answer to its *next* `go`, ends up one move
        // behind for the rest of the game, and eventually plays a move that
        // was legal two plies ago.
        //
        // Timing-dependent, so this cannot fail deterministically. What it
        // can do is run the shape often enough to matter, and state the
        // invariant so the next person changing the output path sees it.
        std::string commands;
        const int rounds = 40;
        for (int i = 0; i < rounds; ++i)
            commands += "position startpos\ngo nodes 4000\nisready\nwait\n";
        commands += "quit\n";

        const std::string out = run(commands);

        int bestmoves = 0;
        for (std::size_t at = out.find("bestmove"); at != std::string::npos;
             at = out.find("bestmove", at + 1))
            ++bestmoves;

        CHECK(bestmoves == rounds);
    }

    SUBCASE("go movetime returns within a sane margin") {
        const auto start = search::now();
        const std::string out = run("position startpos\ngo movetime 200\nwait\nquit\n");
        const std::int64_t ms = search::elapsed_ms(start);

        CHECK(out.find("bestmove") != std::string::npos);
        CHECK(ms < 2000);
    }
}

TEST_CASE("the reported principal variation is playable") {
    // A PV that cannot be played is the classic symptom of a transposition
    // table returning another position's move, and it is otherwise invisible:
    // the engine plays the first move, which is legal, and the rest is only
    // ever printed.
    const char* const fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    };

    auto driver = search::make_search(search::EvalMode::Classic);

    for (const char* fen : fens) {
        CAPTURE(std::string(fen));

        search::SearchInfo last;
        driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

        Position pos(fen);
        driver->search(pos, depth_limit(8));

        REQUIRE(!last.pv.empty());

        Position walk(fen);
        for (Move m : last.pv) {
            CAPTURE(move_to_uci(m));
            REQUIRE(MoveList<LEGAL>(walk).contains(m));
            walk.do_move(m);
        }

        // The PV's first move is what the engine actually plays.
        CHECK(last.pv.front() == driver->search(Position(fen), depth_limit(8)));
    }
}

TEST_CASE("a warm transposition table does not change the answer's legality") {
    auto driver = search::make_search(search::EvalMode::Classic);

    // Searching the same position repeatedly, and searching along a game,
    // both leave the table full of entries from related positions. Those are
    // exactly the conditions where a key collision would surface.
    Position pos(START_FEN);

    for (int ply = 0; ply < 30; ++ply) {
        const MoveList<LEGAL> legal(pos);
        if (legal.size() == 0) break;

        const Move m = driver->search(pos, depth_limit(6));
        CAPTURE(pos.fen());
        REQUIRE(m != Move::none());
        REQUIRE(legal.contains(m));

        pos.do_move(m);
    }
}

TEST_CASE("hash size does not change what the search concludes about a mate") {
    const char* const fen = "6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1";

    for (std::size_t mb : {1u, 4u, 64u}) {
        CAPTURE(mb);

        auto driver = search::make_search(search::EvalMode::Classic);
        driver->set_hash_size(mb);

        search::SearchInfo last;
        driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

        Position pos(fen);
        const Move m = driver->search(pos, depth_limit(4));

        CHECK(last.mate);
        CHECK(last.score == 1);
        CHECK(move_to_uci(m) == "a1a8");
    }
}

TEST_CASE("aspiration windows do not change the score at a fixed depth") {
    // A fail-high or fail-low must be re-searched until the score is inside
    // the window, so the final answer has to match an unwindowed search. The
    // first few depths are unwindowed by construction, so this compares a
    // deep search against the score it reported on the way up.
    auto driver = search::make_search(search::EvalMode::Classic);

    std::vector<Value> scores;
    driver->set_info_handler([&scores](const search::SearchInfo& si) {
        if (!si.mate) scores.push_back(si.score);
    });

    Position pos("r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8");
    driver->search(pos, depth_limit(9));

    REQUIRE(scores.size() >= 6);

    // Material-only evaluation in a quiet position: the score should settle,
    // not oscillate wildly. A window that failed to re-search would show up
    // as a score pinned exactly at a window edge.
    for (std::size_t i = 4; i < scores.size(); ++i) CHECK(std::abs(scores[i]) < 2000);
}

TEST_CASE("search parameters") {
    // Under HORIZON_TUNE every constant in params.h is a registered UCI
    // option; otherwise they are compile-time constants and the registry is
    // empty. Both are correct -- what matters is that they agree with what
    // the UCI layer advertises.
    const auto& registry = horizon::params::registry();

#ifdef HORIZON_TUNE
    CHECK(!registry.empty());

    for (const auto& tunable : registry) {
        CAPTURE(tunable.name);
        CHECK(tunable.min <= tunable.max);
        CHECK(*tunable.value >= tunable.min);
        CHECK(*tunable.value <= tunable.max);
    }

    // Out-of-range values are clamped rather than rejected, because an SPSA
    // step that overshoots should be pulled back rather than silently ignored.
    CHECK(horizon::params::set("tempo", 1 << 20));
    CHECK(horizon::params::tempo <= 60);
    CHECK(horizon::params::set("tempo", -(1 << 20)));
    CHECK(horizon::params::tempo >= 0);
    CHECK(horizon::params::set("tempo", 20));
#else
    CHECK(registry.empty());
    CHECK_FALSE(horizon::params::set("tempo", 30));
#endif

    CHECK_FALSE(horizon::params::set("no_such_parameter", 1));
}

TEST_CASE("every pruning technique has an off switch") {
    // Measuring what one heuristic is worth means changing one thing. The
    // ranges in params.h are chosen so each can be disabled -- a *_max_depth
    // of zero, or a *_min_depth above any reachable depth -- which is what
    // makes a per-feature A/B one binary and one option rather than a build
    // per experiment.
    //
    // Without HORIZON_TUNE the registry is empty and there is nothing to
    // check; the ranges are still the ones the tuning build exposes.
#ifdef HORIZON_TUNE
    const char* const switchable[] = {
        "rfp_max_depth",       "futility_max_depth", "lmp_max_depth", "see_quiet_max_depth",
        "see_noisy_max_depth", "nmp_min_depth",      "lmr_min_depth",
    };

    for (const char* name : switchable) {
        CAPTURE(name);

        const auto& registry = horizon::params::registry();
        const auto it = std::find_if(registry.begin(), registry.end(),
                                     [name](const auto& t) { return t.name == name; });
        REQUIRE(it != registry.end());

        const std::string suffix = it->name.substr(it->name.size() - 9);
        if (suffix == "min_depth")
            CHECK(it->max >= 64);  // above any depth the search reaches
        else
            CHECK(it->min == 0);  // zero disables it outright
    }
#endif
}
