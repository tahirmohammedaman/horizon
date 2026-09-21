// Self-play data generation.
//
// Texel tuning needs positions labelled with the result of the game they came
// from, and a great many of them. This plays games against itself at a fixed
// node count and writes out the positions worth fitting to.
//
// **Which positions those are is most of the design.** A handcrafted
// evaluation is a static judgement, so it can only be fitted against
// positions where a static judgement means something. Three filters, and
// each one is there because leaving it out teaches the evaluation something
// false:
//
//  - **In check** -- the side to move has no choice, and the score belongs to
//    the moves available rather than to the pieces.
//  - **The best move is a capture or a promotion** -- the search's score
//    reflects a sequence it intends to play, and fitting a static evaluation
//    to it teaches the tables to anticipate tactics they cannot see.
//  - **The opening plies** -- they came from a book or a random walk, so they
//    are not positions this engine would choose, and there are far more of
//    them per game than of anything else.
//
// Two output formats. `epd` is text, one position per line, and is what
// Texel reads. `packed` is the 32-byte record in `horizon/packed.h`, which is
// what the network trains from -- the same positions, the same filters, the
// same score and result, only smaller and with no parsing on the read side.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/packed.h"
#include "horizon/position.h"
#include "horizon/random.h"
#include "horizon/search.h"

#include "tools.h"

namespace horizon::tools {

namespace {

struct Options {
    int games = 1000;
    std::uint64_t nodes = 5000;
    int threads = 1;
    int openingPlies = 8;
    int maxPlies = 400;
    std::uint64_t seed = 0;
    std::string book;
    std::string out = "quiet.epd";
    bool packed = false;

    // A game is adjudicated once both sides have agreed for this many plies
    // that it is decided by at least this much. At 5000 nodes most games are
    // long since over by the time they end, and the tail of a won game is
    // the least useful data in it.
    int resignScore = 1200;
    int resignPlies = 8;

    // Positions whose search score is past this are dropped: a position that
    // is winning by a queen teaches the evaluation nothing except how to
    // agree with itself.
    int maxRecordedScore = 1500;

    // At most this many positions from any one game, spread evenly across
    // it.
    //
    // Every position in a game carries the same label, and they are highly
    // correlated with each other, so eighty positions from one game are
    // nothing like eighty observations -- they are closer to one. A fit
    // given a million such positions from fourteen thousand games behaves
    // like a fit given fourteen thousand samples, and with nine hundred
    // parameters that overfits badly. Fewer positions from many more games
    // is strictly the better trade for the same wall clock.
    int perGame = 12;
};

struct Sample {
    std::string fen;  // empty in packed mode
    PackedPosition record;
    double result = 0.5;  // from White's point of view
    int score = 0;        // the search's own score, also from White's
    std::uint64_t game = 0;
};

// One game's worth of counters, summed across threads for the report.
struct Stats {
    std::atomic<std::uint64_t> games{0};
    std::atomic<std::uint64_t> positions{0};
    std::atomic<std::uint64_t> whiteWins{0};
    std::atomic<std::uint64_t> blackWins{0};
    std::atomic<std::uint64_t> draws{0};
    std::atomic<std::uint64_t> adjudicated{0};
};

std::vector<std::vector<std::string>> read_book(const std::string& path, std::ostream& out) {
    std::vector<std::vector<std::string>> lines;
    std::ifstream file(path);

    if (!file) {
        out << "could not open book " << path << "\n";
        return lines;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::istringstream is(line);
        std::vector<std::string> moves;
        for (std::string token; is >> token;) moves.push_back(token);
        if (!moves.empty()) lines.push_back(std::move(moves));
    }

    return lines;
}

// A random legal opening, used when there is no book. Rejected and retried
// if it reaches a position with no moves; balance is not checked here,
// because a book screened by the engine (D28) is the better answer and this
// is the fallback.
bool random_opening(Position& pos, PRNG& rng, int plies) {
    for (int i = 0; i < plies; ++i) {
        const MoveList<LEGAL> legal(pos);
        if (legal.size() == 0) return false;
        pos.do_move(legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move);
    }
    return MoveList<LEGAL>(pos).size() != 0;
}

bool apply_book_line(Position& pos, const std::vector<std::string>& moves) {
    for (const std::string& uci : moves) {
        const Move m = uci_to_move(pos, uci);
        if (m == Move::none()) return false;
        pos.do_move(m);
    }
    return MoveList<LEGAL>(pos).size() != 0;
}

// The result from White's point of view, or -1 when the game is still going.
double terminal_result(const Position& pos) {
    if (MoveList<LEGAL>(pos).size() == 0)
        return pos.checkers() ? (pos.side_to_move() == WHITE ? 0.0 : 1.0) : 0.5;

    if (pos.rule50_count() >= 100 || pos.is_insufficient_material() ||
        pos.is_threefold_repetition())
        return 0.5;

    return -1.0;
}

void play_games(const Options& opt, int worker, int games,
                const std::vector<std::vector<std::string>>& book, std::vector<Sample>& samples,
                Stats& stats) {
    auto driver = search::make_search(search::EvalMode::Classic);
    PRNG rng(opt.seed + 0x9E3779B97F4A7C15ULL * (worker + 1));

    search::SearchInfo last;
    driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

    for (int g = 0; g < games; ++g) {
        Position pos(START_FEN);

        if (!book.empty()) {
            const auto& line = book[rng.rand<std::uint64_t>() % book.size()];
            if (!apply_book_line(pos, line)) continue;
        } else if (!random_opening(pos, rng, opt.openingPlies)) {
            continue;
        }

        driver->clear();

        struct Pending {
            std::string fen;
            PackedPosition record;
            int score;
        };
        std::vector<Pending> pending;
        double result = -1.0;
        int decisiveFor = 0;
        int decisiveSign = 0;

        for (int ply = 0; ply < opt.maxPlies; ++ply) {
            result = terminal_result(pos);
            if (result >= 0.0) break;

            search::Limits limits;
            limits.nodes = opt.nodes;

            last = search::SearchInfo{};
            const Move best = driver->search(pos, limits);
            if (best == Move::none()) break;

            // The score comes back from the side to move's point of view.
            const int white = pos.side_to_move() == WHITE ? last.score : -last.score;

            const bool quiet = !pos.checkers() && !pos.capture(best) &&
                               best.type_of() != PROMOTION && !last.mate &&
                               std::abs(white) <= opt.maxRecordedScore;

            // The search score is recorded alongside the position, not only
            // the eventual result.
            //
            // A game result is one bit about a position and a very noisy
            // one: a winning position later thrown away is labelled a loss.
            // The search score is a lower-variance opinion about the same
            // position, better than the static evaluation by exactly the
            // amount the search is worth. Blending the two is what the NNUE
            // pipeline will do for the same reason (SPEC 8.2); the tuner's
            // --lambda picks the mix.
            if (quiet)
                pending.push_back(Pending{opt.packed ? std::string() : pos.fen(),
                                          pack(pos, white, PACKED_UNKNOWN), white});

            // Adjudication. The tail of a decided game is the least useful
            // data in it, and at these node counts there is a lot of tail.
            const int sign = white > opt.resignScore ? 1 : (white < -opt.resignScore ? -1 : 0);
            decisiveFor = (sign != 0 && sign == decisiveSign) ? decisiveFor + 1 : 1;
            decisiveSign = sign;

            if (sign != 0 && decisiveFor >= opt.resignPlies) {
                result = sign > 0 ? 1.0 : 0.0;
                stats.adjudicated.fetch_add(1, std::memory_order_relaxed);
                break;
            }

            pos.do_move(best);
        }

        // A game that hit the ply cap without being decided is a draw as far
        // as the data is concerned. Throwing it away would bias the set
        // towards games that end, which are the sharp ones.
        if (result < 0.0) result = 0.5;

        // Spread the sample evenly over the game rather than taking the
        // first N: the opening and the endgame are different problems, and
        // a set drawn only from move 10 to move 20 would say so.
        const std::uint64_t id = (std::uint64_t(worker) << 40) | std::uint64_t(g);
        const int keep = opt.perGame > 0 ? std::min<int>(opt.perGame, int(pending.size()))
                                         : int(pending.size());

        for (int n = 0; n < keep; ++n) {
            const std::size_t at = keep == int(pending.size())
                                       ? std::size_t(n)
                                       : std::size_t(double(n) * double(pending.size() - 1) /
                                                     double(keep - 1 ? keep - 1 : 1));
            Sample s{pending[at].fen, pending[at].record, result, pending[at].score, id};
            s.record.result = result == 1.0   ? PACKED_WHITE_WIN
                              : result == 0.0 ? PACKED_BLACK_WIN
                                              : PACKED_DRAW;
            samples.push_back(std::move(s));
        }

        stats.games.fetch_add(1, std::memory_order_relaxed);
        stats.positions.fetch_add(std::uint64_t(keep), std::memory_order_relaxed);
        if (result == 1.0)
            stats.whiteWins.fetch_add(1, std::memory_order_relaxed);
        else if (result == 0.0)
            stats.blackWins.fetch_add(1, std::memory_order_relaxed);
        else
            stats.draws.fetch_add(1, std::memory_order_relaxed);
    }
}

bool parse(const std::vector<std::string>& args, Options& opt, std::ostream& out) {
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next = [&](auto& field) {
            if (i + 1 >= args.size()) return false;
            std::istringstream(args[++i]) >> field;
            return true;
        };

        bool ok = true;
        if (a == "--games")
            ok = next(opt.games);
        else if (a == "--nodes")
            ok = next(opt.nodes);
        else if (a == "--threads")
            ok = next(opt.threads);
        else if (a == "--opening-plies")
            ok = next(opt.openingPlies);
        else if (a == "--max-plies")
            ok = next(opt.maxPlies);
        else if (a == "--seed")
            ok = next(opt.seed);
        else if (a == "--book")
            ok = next(opt.book);
        else if (a == "--out")
            ok = next(opt.out);
        else if (a == "--resign-score")
            ok = next(opt.resignScore);
        else if (a == "--resign-plies")
            ok = next(opt.resignPlies);
        else if (a == "--per-game")
            ok = next(opt.perGame);
        else if (a == "--format") {
            std::string f;
            ok = next(f);
            if (ok && f != "epd" && f != "packed") {
                out << "--format is epd or packed, not " << f << "\n";
                return false;
            }
            opt.packed = f == "packed";
        } else {
            out << "unknown option: " << a << "\n";
            return false;
        }

        if (!ok) {
            out << a << " needs a value\n";
            return false;
        }
    }

    opt.threads = std::max(1, opt.threads);
    opt.games = std::max(1, opt.games);
    return true;
}

}  // namespace

int datagen(const std::vector<std::string>& args, std::ostream& out) {
    Options opt;
    if (!parse(args, opt, out)) return 2;

    std::vector<std::vector<std::string>> book;
    if (!opt.book.empty()) {
        book = read_book(opt.book, out);
        if (book.empty()) return 2;
        out << "book " << opt.book << ": " << book.size() << " openings\n";
    }

    out << "datagen: " << opt.games << " games, " << opt.nodes << " nodes/move, " << opt.threads
        << " threads -> " << opt.out << "\n";

    Stats stats;
    std::vector<std::vector<Sample>> perThread(opt.threads);
    std::vector<std::thread> workers;

    const auto start = std::chrono::steady_clock::now();

    for (int t = 0; t < opt.threads; ++t) {
        // The remainder goes to the first few threads, so `--games 10
        // --threads 4` plays ten games and not eight.
        const int share = opt.games / opt.threads + (t < opt.games % opt.threads ? 1 : 0);
        workers.emplace_back(
            [&, t, share] { play_games(opt, t, share, book, perThread[t], stats); });
    }

    for (std::thread& w : workers) w.join();

    std::ofstream file(opt.out, opt.packed ? std::ios::binary : std::ios::out);
    if (!file) {
        out << "could not write " << opt.out << "\n";
        return 1;
    }

    std::uint64_t written = 0;

    if (opt.packed) {
        for (const auto& chunk : perThread)
            for (const Sample& s : chunk) {
                file.write(reinterpret_cast<const char*>(&s.record), sizeof(s.record));
                ++written;
            }
    } else {
        file << "# Horizon self-play, " << opt.games << " games at " << opt.nodes
             << " nodes/move\n";
        file << "# <fen> ; <result> ; <search score> ; <game id>"
                "   (result and score from White's point of view)\n";

        for (const auto& chunk : perThread)
            for (const Sample& s : chunk) {
                file << s.fen << " ; " << s.result << " ; " << s.score << " ; " << s.game
                     << "\n";
                ++written;
            }
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - start)
                             .count();

    const std::uint64_t games = stats.games.load();
    out << "\n"
        << games << " games in " << elapsed / 1000.0 << "s"
        << "  (" << (elapsed ? games * 1000.0 / double(elapsed) : 0.0) << " games/s)\n"
        << "  W " << stats.whiteWins.load() << "  D " << stats.draws.load() << "  B "
        << stats.blackWins.load() << "   adjudicated " << stats.adjudicated.load() << "\n"
        << "  " << written << " positions written ("
        << (games ? double(written) / double(games) : 0.0) << " per game, at most "
        << opt.perGame << ")\n";

    return 0;
}

}  // namespace horizon::tools
