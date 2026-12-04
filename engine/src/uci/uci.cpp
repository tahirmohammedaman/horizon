#include "horizon/uci.h"

#include <atomic>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/nnue.h"
#include "horizon/notation.h"
#include "horizon/params.h"
#include "horizon/perft.h"
#include "horizon/position.h"
#include "horizon/search.h"
#include "horizon/version.h"

#include "../tools/tools.h"

namespace horizon::uci {

namespace {

// The bench set. Fixed forever: the whole point of the node signature is that
// it is comparable across commits, so changing these positions invalidates
// every number in the git history. Chosen to span openings, middlegames,
// tactics and endgames so that a change to one part of the search shows up.
const char* const BENCH_FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19",
    "r1bq1rk1/pp2ppbp/2np2p1/2n5/2P1P3/2N1BP2/PP1QN1PP/R3KB1R b KQ - 3 10",
    "r1bqk2r/pp2bppp/2n1pn2/3p4/3P4/2NBPN2/PP3PPP/R1BQK2R w KQkq - 4 8",
    "2rq1rk1/pb1nbppp/1p2pn2/8/2BP4/2N1PN2/PP3PPP/R1BQ1RK1 w - - 2 12",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1",
    "8/2p5/8/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1",
    "8/5k2/8/8/8/8/3PPP2/4K3 w - - 0 1",
    "r2q1rk1/1b2bppp/p2p1n2/1p2p3/4P3/1BN2N1P/PPP2PP1/R1BQR1K1 w - - 0 12",
    "2r3k1/p3bp1p/2Bp2p1/8/1P2P3/2P5/6PP/3R2K1 w - - 0 24",
    "1rb2rk1/p1q2ppp/2p1pn2/8/2BP4/2N1PQ2/PP3PPP/R4RK1 w - - 0 15",
    "8/8/8/4k3/8/8/4P3/4K3 w - - 0 1",
};

// The depth is part of the signature, so it is quoted alongside the node
// count, and it rises as the search gets cheaper per node. M3's search had no
// transposition table and no pruning, and depth 7 already cost five seconds;
// with Tier 2 the same depth is a fifth of a second and says almost nothing.
//
// It moves at milestone boundaries, never inside one.
constexpr int BENCH_DEPTH = 13;

// Every write to the output stream goes through here.
//
// The search runs on its own thread and prints `info` lines and `bestmove`
// while the main thread is reading the next command -- and the main thread
// answers `isready` without waiting, which the protocol requires. Two threads
// writing to one stream is undefined behaviour, and in practice it produces
// duplicated or interleaved lines: a GUI reads a stale `bestmove` and plays a
// move from an earlier position.
//
// Rare, timing-dependent, and it looks exactly like a search bug.
std::mutex outputMutex;

void write_line(std::ostream& out, const std::string& line) {
    const std::lock_guard<std::mutex> lock(outputMutex);
    out << line << std::endl;
}

// Everything a `go` needs, plus the thread running it.
class Engine {
public:
    Engine() : search_(search::make_search(search::EvalMode::Classic)) {}

    ~Engine() { wait(); }

    Position& position() { return pos_; }

    void set_info_stream(std::ostream* out) { out_ = out; }

    void go(const search::Limits& limits) {
        wait();

        search_->set_info_handler([this](const search::SearchInfo& si) { print_info(si); });

        thread_ = std::thread([this, limits] {
            const Move best = search_->search(pos_, limits);
            write_line(*out_, "bestmove " + move_to_uci(best));
        });
    }

    void stop() {
        search_->stop();
        wait();
    }

    void wait() {
        if (thread_.joinable()) thread_.join();
    }

    bool searching() const { return thread_.joinable(); }

    search::SearchDriver& driver() { return *search_; }

    void set_hash_size(std::size_t mb) {
        hashMb_ = mb;
        search_->set_hash_size(mb);
    }

    // A new search, not a flag on the old one: each evaluation has its own
    // instantiation (D3). The hash size carries over; the table's contents
    // do not, because scores from one evaluation are not scores in the other.
    void set_eval_mode(search::EvalMode mode) {
        stop();
        search_ = search::make_search(mode);
        search_->set_hash_size(hashMb_);
        mode_ = mode;
    }

    search::EvalMode eval_mode() const { return mode_; }

private:
    void print_info(const search::SearchInfo& si) const {
        std::ostringstream ss;
        ss << "info depth " << si.depth << " seldepth " << si.seldepth << " score "
           << (si.mate ? "mate " : "cp ") << si.score << " nodes " << si.nodes << " nps "
           << (si.elapsedMs > 0 ? si.nodes * 1000 / std::uint64_t(si.elapsedMs) : si.nodes)
           << " hashfull " << si.hashfull << " time " << si.elapsedMs;

        if (!si.pv.empty()) {
            ss << " pv";
            for (Move m : si.pv) ss << ' ' << move_to_uci(m);
        }

        write_line(*out_, ss.str());
    }

    Position pos_{START_FEN};
    std::unique_ptr<search::SearchDriver> search_;
    search::EvalMode mode_ = search::EvalMode::Classic;
    std::size_t hashMb_ = 16;
    std::thread thread_;
    std::ostream* out_ = &std::cout;
};

// ---------------------------------------------------------------------------
// Command parsing
// ---------------------------------------------------------------------------

void cmd_position(Engine& engine, std::istringstream& is, std::ostream& out) {
    std::string token, fen;
    is >> token;

    if (token == "startpos") {
        fen = START_FEN;
        is >> token;  // consume "moves" if present
    } else if (token == "fen") {
        while (is >> token && token != "moves") fen += token + " ";
    } else {
        return;
    }

    try {
        engine.position().set(fen);
    } catch (const std::invalid_argument& e) {
        write_line(out, std::string("info string ") + e.what());
        return;
    }

    if (token != "moves") return;

    while (is >> token) {
        const Move m = uci_to_move(engine.position(), token);
        if (m == Move::none()) {
            write_line(out, "info string illegal move in position command: " + token);
            return;
        }
        engine.position().do_move(m);
    }
}

search::Limits parse_go(std::istringstream& is) {
    search::Limits limits;
    std::string token;

    while (is >> token) {
        if (token == "wtime")
            is >> limits.time[WHITE];
        else if (token == "btime")
            is >> limits.time[BLACK];
        else if (token == "winc")
            is >> limits.inc[WHITE];
        else if (token == "binc")
            is >> limits.inc[BLACK];
        else if (token == "movestogo")
            is >> limits.movestogo;
        else if (token == "depth")
            is >> limits.depth;
        else if (token == "nodes")
            is >> limits.nodes;
        else if (token == "movetime")
            is >> limits.movetime;
        else if (token == "infinite")
            limits.infinite = true;
    }

    return limits;
}

void cmd_setoption(Engine& engine, std::istringstream& is, std::ostream& out) {
    std::string token, name, value;

    is >> token;  // "name"
    while (is >> token && token != "value") name += (name.empty() ? "" : " ") + token;
    while (is >> token) value += (value.empty() ? "" : " ") + token;

    if (name == "Hash") {
        try {
            engine.set_hash_size(std::stoul(value));
        } catch (const std::exception&) {
            write_line(out, "info string Hash needs a size in MB");
        }
        return;
    }

    // Threads is accepted and ignored until Lazy SMP lands in M5. Rejecting it
    // would make the engine fail to load in a GUI for no reason.
    if (name == "Threads" || name == "Ponder") return;

    if (name == "EvalFile") {
        if (value.empty() || value == "<empty>") return;
        std::string error;
        if (nnue::load(value, error))
            write_line(out, "info string loaded net " + value + " hash " + nnue::short_hash());
        else
            write_line(out, "info string " + error);
        return;
    }

    // NNUE without a net would evaluate every position as zero and play
    // legal, confident nonsense. Refused rather than allowed.
    if (name == "EvalMode") {
        if (value == "Classic") {
            engine.set_eval_mode(search::EvalMode::Classic);
        } else if (value == "NNUE") {
            if (!nnue::network()) {
                write_line(out, "info string EvalMode NNUE needs a net; set EvalFile first");
                return;
            }
            engine.set_eval_mode(search::EvalMode::Nnue);
        } else {
            write_line(out, "info string EvalMode is Classic or NNUE, not " + value);
            return;
        }
        write_line(out, "info string eval " + std::string(value) +
                            (value == "NNUE" ? " net " + nnue::short_hash() + " simd " +
                                                   nnue::name(nnue::active_simd())
                                             : ""));
        return;
    }

    if (name == "Clear" || name == "Clear Hash") {
        engine.driver().clear();
        return;
    }

    try {
        if (params::set(name, std::stoi(value))) return;
    } catch (const std::exception&) {
        // fall through to the unknown-option message
    }

    write_line(out, "info string unknown option: " + name);
}

// Terminal-state detection, reported by the one component that is allowed to
// know the rules (D5). The backend, the frontend and the test harness all ask
// this rather than deciding for themselves, so there is exactly one
// implementation and it is the perft-verified one.
void cmd_status(Engine& engine, std::ostream& out) {
    const Position& pos = engine.position();
    const std::size_t legal = MoveList<LEGAL>(pos).size();

    const char* result = "none";
    if (legal == 0)
        result = pos.checkers() ? "checkmate" : "stalemate";
    else if (pos.rule50_count() >= 100)
        result = "draw-fifty";
    else if (pos.is_insufficient_material())
        result = "draw-material";
    else if (pos.is_threefold_repetition())
        result = "draw-repetition";

    std::ostringstream ss;
    ss << "status"
       << " sidetomove " << (pos.side_to_move() == WHITE ? "white" : "black")  //
       << " legal " << legal                                                   //
       << " check " << (pos.checkers() ? "true" : "false")                     //
       << " result " << result                                                 //
       << " fen " << pos.fen();

    write_line(out, ss.str());
}

// The legal moves, each with its SAN spelling.
//
// `perft 1` already lists the legal moves, and the match harness uses it for
// exactly that. The web frontend needs the same list *and* SAN for every move
// in it -- SAN needs the legal move list to disambiguate, so deriving it
// anywhere else would mean a second rules implementation, which is the thing
// D5 exists to prevent.
//
// One line, because two threads share this stream and a line is the unit that
// cannot interleave. The format is `<uci>:<san>` per move; SAN has no colon
// in it, and neither does a UCI move string.
void cmd_moves(Engine& engine, std::ostream& out) {
    Position& pos = engine.position();
    const MoveList<LEGAL> legal(pos);

    std::ostringstream ss;
    ss << "moves " << legal.size();
    for (const ExtMove& em : legal)
        ss << ' ' << move_to_uci(em.move) << ':' << move_to_san(pos, em.move);

    write_line(out, ss.str());
}

// A line of moves in SAN, played forward from the current position: the
// principal variation a search reports is UCI, and the Play page shows it to
// people (G23). Each move's SAN depends on the position the moves before it
// reached, so the conversion has to play the line, and only the engine may
// (D5).
//
//   san e2e4 e7e5 g1f3   ->   san 3 e4 e5 Nf3
//
// Conversion stops at the first move that is not legal where it stands, and
// the line ends `illegal <move>`: the moves before it are still right. A copy
// of the position is used, so this is safe while a search is running.
void cmd_san(Engine& engine, std::istringstream& is, std::ostream& out) {
    Position pos = engine.position();
    std::vector<std::string> sans;
    std::string token, illegal;

    while (is >> token) {
        const Move m = uci_to_move(pos, token);
        if (m == Move::none()) {
            illegal = token;
            break;
        }
        sans.push_back(move_to_san(pos, m));
        pos.do_move(m);
    }

    std::ostringstream ss;
    ss << "san " << sans.size();
    for (const std::string& san : sans) ss << ' ' << san;
    if (!illegal.empty()) ss << " illegal " << illegal;

    write_line(out, ss.str());
}

void cmd_perft(Engine& engine, std::istringstream& is, std::ostream& out) {
    int depth = 1;
    is >> depth;

    const auto start = search::now();
    const auto divided = perft_divide(engine.position(), depth);

    std::ostringstream ss;
    std::uint64_t total = 0;
    for (const auto& d : divided) {
        ss << d.move << ": " << d.nodes << "\n";
        total += d.nodes;
    }

    const std::int64_t ms = search::elapsed_ms(start);
    ss << "\nnodes " << total << " time " << ms << " nps "
       << (ms > 0 ? total * 1000 / std::uint64_t(ms) : total);

    write_line(out, ss.str());
}

}  // namespace

BenchResult bench(int depth, std::ostream& out) {
    BenchResult result;
    const auto start = search::now();

    auto driver = search::make_search(search::EvalMode::Classic);

    for (const char* fen : BENCH_FENS) {
        Position pos(fen);

        search::Limits limits;
        limits.depth = depth;

        // A fresh table per position: carrying one over would make the node
        // count depend on the order the positions are listed in.
        driver->clear();
        const Move best = driver->search(pos, limits);
        result.nodes += driver->nodes();

        write_line(out, "info string bench " + std::string(fen) + " bestmove " +
                            move_to_uci(best) + " nodes " + std::to_string(driver->nodes()));
    }

    result.elapsedMs = search::elapsed_ms(start);

    std::ostringstream summary;
    summary << "\n===========================\n"
            << "Bench depth     : " << depth << "\n"
            << "Total time (ms) : " << result.elapsedMs << "\n"
            << "Nodes searched  : " << result.nodes << "\n"
            << "Nodes/second    : "
            << (result.elapsedMs > 0 ? result.nodes * 1000 / std::uint64_t(result.elapsedMs)
                                     : result.nodes);

    write_line(out, summary.str());

    return result;
}

void loop(std::istream& in, std::ostream& out) {
    Engine engine;
    engine.set_info_stream(&out);

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream is(line);
        std::string token;
        is >> token;

        if (token.empty()) continue;

        if (token == "quit") {
            engine.stop();
            break;
        }

        if (token == "stop") {
            engine.stop();
        } else if (token == "uci") {
            std::ostringstream ss;
            ss << "id name " << engine_id() << "\n"
               << "id author Tahir Mohammedaman\n"
               << "option name Hash type spin default 16 min 1 max 65536\n"
               << "option name Threads type spin default 1 min 1 max 1024\n"
               << "option name EvalMode type combo default Classic var Classic var NNUE\n"
               << "option name EvalFile type string default <empty>\n";

            for (const params::Tunable& t : params::registry())
                ss << "option name " << t.name << " type spin default " << *t.value << " min "
                   << t.min << " max " << t.max << "\n";

            ss << "uciok";
            write_line(out, ss.str());
        } else if (token == "isready") {
            // Must answer even mid-search, so this deliberately does not wait.
            write_line(out, "readyok");
        } else if (token == "ucinewgame") {
            engine.stop();
            engine.driver().clear();
        } else if (token == "setoption") {
            cmd_setoption(engine, is, out);
        } else if (token == "position") {
            engine.stop();
            cmd_position(engine, is, out);
        } else if (token == "go") {
            engine.go(parse_go(is));
        } else if (token == "wait") {
            engine.wait();  // not UCI; lets scripts and tests synchronise
        } else if (token == "d") {
            write_line(out, engine.position().pretty());
        } else if (token == "eval") {
            write_line(out, "evaluation " +
                                std::to_string(engine.driver().evaluate(engine.position())) +
                                " cp");
        } else if (token == "status") {
            cmd_status(engine, out);
        } else if (token == "moves") {
            cmd_moves(engine, out);
        } else if (token == "san") {
            cmd_san(engine, is, out);
        } else if (token == "perft") {
            cmd_perft(engine, is, out);
        } else if (token == "bench") {
            int depth = BENCH_DEPTH;
            is >> depth;
            engine.stop();
            bench(depth, out);
        } else {
            write_line(out, "info string unknown command: " + token);
        }
    }

    engine.stop();
}

int run_command(const std::vector<std::string>& args, std::ostream& out) {
    if (args.empty()) return -1;

    if (args[0] == "bench") {
        int depth = BENCH_DEPTH;
        if (args.size() > 1) depth = std::stoi(args[1]);
        bench(depth, out);
        return 0;
    }

    if (args[0] == "datagen")
        return tools::datagen(std::vector<std::string>(args.begin() + 1, args.end()), out);

    if (args[0] == "texel")
        return tools::texel(std::vector<std::string>(args.begin() + 1, args.end()), out);

    if (args[0] == "pack")
        return tools::pack(std::vector<std::string>(args.begin() + 1, args.end()), out);

    if (args[0] == "unpack")
        return tools::unpack(std::vector<std::string>(args.begin() + 1, args.end()), out);

    if (args[0] == "epd")
        return tools::epd(std::vector<std::string>(args.begin() + 1, args.end()), out);

    if (args[0] == "perft") {
        const int depth = args.size() > 1 ? std::stoi(args[1]) : 1;

        std::string fen = START_FEN;
        if (args.size() > 2) {
            fen.clear();
            for (std::size_t i = 2; i < args.size(); ++i) fen += args[i] + " ";
        }

        Position pos(fen);
        std::istringstream is(std::to_string(depth));

        Engine engine;
        engine.position() = pos;
        cmd_perft(engine, is, out);
        return 0;
    }

    return -1;
}

}  // namespace horizon::uci
