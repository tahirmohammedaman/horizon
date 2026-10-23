// Self-play data generation.
//
// Texel tuning needs positions labelled with the result of the game they came
// from, and a great many of them; so does the network (SPEC 8.2). This plays
// games against itself at a fixed node count and writes out the positions
// worth fitting to. With `--net` the games are played by HorizonNN, which is
// how each network generation makes the data for the next (D44); without it,
// by HorizonClassic, which is what Texel reads.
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
//
// **Packed output streams.** A network generation wants hundreds of millions
// of positions and most of a day, so nothing is held in memory: each thread
// appends a game's records to its own shard, `<out>/t<NN>-s<seed>.bin`, as
// the game ends. A run that is stopped (SIGINT, SIGTERM or SIGHUP) finishes
// the games in progress and exits; one that is killed loses only those. The
// shards of one thread, concatenated in thread order, are byte for byte the
// single file this tool used to write. EPD is small and stays one file.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/nnue.h"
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
    bool gamesGiven = false;
    std::uint64_t positions = 0;  // stop once this many are written; 0 = no limit
    std::uint64_t nodes = 5000;
    int threads = 1;
    int maxPlies = 400;
    std::uint64_t seed = 0;
    std::string book;
    std::string out = "quiet.epd";
    bool packed = false;

    // The network that plays, and the name its games go under in
    // --sample-games. No network: HorizonClassic plays.
    std::string net;
    std::string name;

    // A random walk of between `openingPlies` and `openingPliesMax` plies,
    // then -- when `openingMaxScore` is set -- a search of the position it
    // reaches at the game's own node count, and another walk if that search
    // has either side ahead by more than this. Unscreened 8-ply walks score
    // 60% for White (G7), which is a result the data would then teach. Both
    // default to off, which is the walk Texel's data was made with.
    int openingPlies = 8;
    int openingPliesMax = 0;  // 0 = the same as openingPlies
    int openingMaxScore = 0;  // centipawns; 0 = no screen

    // One game in this many is written to --sample-games as a JSON line in
    // `run_match.py --games`'s format, so `testing/watch_match.py` can follow
    // the run.
    std::string sampleGames;
    int sampleEvery = 500;

    int progressSeconds = 30;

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
    // is strictly the better trade for the same wall clock. (A network with
    // 400k weights trained on 200M rows is not short of samples, so its
    // data keeps them all: --per-game 0, D44.)
    int perGame = 12;
};

struct Sample {
    std::string fen;
    double result = 0.5;  // from White's point of view
    int score = 0;        // the search's own score, also from White's
    std::uint64_t game = 0;
};

// Counters summed across threads, for the progress lines and the report.
struct Stats {
    std::atomic<std::uint64_t> games{0};
    std::atomic<std::uint64_t> positions{0};
    std::atomic<std::uint64_t> whiteWins{0};
    std::atomic<std::uint64_t> blackWins{0};
    std::atomic<std::uint64_t> draws{0};
    std::atomic<std::uint64_t> adjudicated{0};
    std::atomic<std::uint64_t> openingRejects{0};
    std::atomic<std::uint64_t> sampled{0};
    std::atomic<bool> writeFailed{false};
};

// Set by a signal: finish the games in progress, then stop.
std::atomic<bool> stopRequested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

extern "C" void request_stop(int) { stopRequested.store(true, std::memory_order_relaxed); }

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

// A random legal walk. Fails if it reaches a position with no moves.
bool random_walk(Position& pos, PRNG& rng, int plies, std::vector<Move>& moves) {
    for (int i = 0; i < plies; ++i) {
        const MoveList<LEGAL> legal(pos);
        if (legal.size() == 0) return false;
        const Move m = legal.begin()[rng.rand<std::uint64_t>() % legal.size()].move;
        moves.push_back(m);
        pos.do_move(m);
    }
    return MoveList<LEGAL>(pos).size() != 0;
}

bool apply_book_line(Position& pos, const std::vector<std::string>& line,
                     std::vector<Move>& moves) {
    for (const std::string& uci : line) {
        const Move m = uci_to_move(pos, uci);
        if (m == Move::none()) return false;
        moves.push_back(m);
        pos.do_move(m);
    }
    return MoveList<LEGAL>(pos).size() != 0;
}

// A random opening, screened when --opening-max-score asks for it. The
// screening search is left in the transposition table, because it is a
// search of the position the game starts from.
bool random_opening(const Options& opt, Position& pos, PRNG& rng, search::SearchDriver& driver,
                    search::SearchInfo& last, std::vector<Move>& moves, Stats& stats) {
    // Bounded, so a screen no walk can pass ends the game rather than the
    // thread.
    for (int attempt = 0; attempt < 1000; ++attempt) {
        pos.set(START_FEN);
        moves.clear();

        int plies = opt.openingPlies;
        if (opt.openingPliesMax > opt.openingPlies)
            plies += int(rng.rand<std::uint64_t>() %
                         std::uint64_t(opt.openingPliesMax - opt.openingPlies + 1));

        if (!random_walk(pos, rng, plies, moves)) return false;

        driver.clear();
        if (opt.openingMaxScore <= 0) return true;

        search::Limits limits;
        limits.nodes = opt.nodes;
        last = search::SearchInfo{};
        driver.search(pos, limits);
        if (!last.mate && std::abs(last.score) <= opt.openingMaxScore) return true;

        stats.openingRejects.fetch_add(1, std::memory_order_relaxed);
        if (stopRequested.load(std::memory_order_relaxed)) return false;
    }
    return false;
}

// The result from White's point of view, or -1 when the game is still going;
// `reason` is the engine's own name for how it ended (`status` in the UCI
// layer).
double terminal_result(const Position& pos, const char*& reason) {
    if (MoveList<LEGAL>(pos).size() == 0) {
        reason = pos.checkers() ? "checkmate" : "stalemate";
        return pos.checkers() ? (pos.side_to_move() == WHITE ? 0.0 : 1.0) : 0.5;
    }

    if (pos.rule50_count() >= 100)
        reason = "draw-fifty";
    else if (pos.is_insufficient_material())
        reason = "draw-material";
    else if (pos.is_threefold_repetition())
        reason = "draw-repetition";
    else
        return -1.0;
    return 0.5;
}

// --sample-games: one JSON line per sampled game, flushed as it is written,
// so a viewer can follow the file while the run goes on.
class SampleFile {
public:
    bool open(const std::string& path) {
        file_.open(path, std::ios::app);
        return bool(file_);
    }
    explicit operator bool() const { return file_.is_open(); }

    void write(const std::string& line) {
        const std::lock_guard<std::mutex> lock(mutex_);
        file_ << line << '\n';
        file_.flush();
    }

private:
    std::mutex mutex_;
    std::ofstream file_;
};

double unix_time() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// Strings here are names, moves and FENs, none of which needs escaping
// beyond quotes and backslashes; a name is the only one a user chooses.
std::string quoted(const std::string& s) {
    std::string q = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') q += '\\';
        q += c;
    }
    return q + '"';
}

struct SampledPly {
    std::string move;
    std::string fen;  // the position the move was played from
    int score;        // the mover's, in centipawns, or moves to mate
    bool mate;
    int depth;
};

template <typename T, typename F>
std::string json_array(const std::vector<T>& v, F each) {
    std::string s = "[";
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) s += ", ";
        s += each(v[i]);
    }
    return s + "]";
}

std::string game_line(const Options& opt, std::uint64_t index, std::uint64_t number,
                      const std::vector<Move>& opening, const std::vector<SampledPly>& plies,
                      double result, const std::string& reason, const std::string& finalFen) {
    std::ostringstream os;
    os << "{\"type\": \"game\", \"pair\": " << index << ", \"game\": 0, \"number\": " << number
       << ", \"white\": " << quoted(opt.name) << ", \"black\": " << quoted(opt.name)
       << ", \"opening\": "
       << json_array(opening, [](Move m) { return quoted(move_to_uci(m)); }) << ", \"moves\": "
       << json_array(plies, [](const SampledPly& p) { return quoted(p.move); })
       << ", \"fens\": " << json_array(plies, [](const SampledPly& p) { return quoted(p.fen); })
       << ", \"scores\": "
       << json_array(plies,
                     [](const SampledPly& p) {
                         return p.mate ? std::string("null") : std::to_string(p.score);
                     })
       << ", \"mates\": "
       << json_array(plies,
                     [](const SampledPly& p) {
                         return p.mate ? std::to_string(p.score) : std::string("null");
                     })
       << ", \"depths\": "
       << json_array(plies, [](const SampledPly& p) { return std::to_string(p.depth); })
       << ", \"result\": "
       << quoted(result == 1.0   ? "1-0"
                 : result == 0.0 ? "0-1"
                                 : "1/2-1/2")
       << ", \"reason\": " << quoted(reason) << ", \"final_fen\": " << quoted(finalFen)
       << ", \"time\": " << std::fixed << std::setprecision(3) << unix_time() << "}";
    return os.str();
}

// A thread's packed output. Opened at its first game, so a thread that
// finishes none leaves no empty file behind (the trainer memory-maps every
// file it is given, and an empty one cannot be mapped).
struct Shard {
    std::string path;
    std::ofstream file;

    bool write(const std::vector<PackedPosition>& records) {
        if (records.empty()) return true;
        if (!file.is_open()) file.open(path, std::ios::binary | std::ios::app);
        file.write(reinterpret_cast<const char*>(records.data()),
                   std::streamsize(records.size() * sizeof(PackedPosition)));
        file.flush();
        return bool(file);
    }
};

std::string shard_path(const Options& opt, int thread) {
    std::ostringstream os;
    os << "t" << std::setw(2) << std::setfill('0') << thread << "-s" << opt.seed << ".bin";
    return (std::filesystem::path(opt.out) / os.str()).string();
}

bool should_stop(const Options& opt, const Stats& stats) {
    return stopRequested.load(std::memory_order_relaxed) ||
           stats.writeFailed.load(std::memory_order_relaxed) ||
           (opt.positions && stats.positions.load(std::memory_order_relaxed) >= opt.positions);
}

void play_games(const Options& opt, int worker, int games,
                const std::vector<std::vector<std::string>>& book, std::vector<Sample>& samples,
                Shard& shard, SampleFile& sampleFile, Stats& stats) {
    auto driver = search::make_search(opt.net.empty() ? search::EvalMode::Classic
                                                      : search::EvalMode::Nnue);
    PRNG rng(opt.seed + 0x9E3779B97F4A7C15ULL * (worker + 1));

    search::SearchInfo last;
    driver->set_info_handler([&last](const search::SearchInfo& si) { last = si; });

    std::vector<Move> opening;
    std::vector<PackedPosition> records;
    std::vector<SampledPly> sampledPlies;
    std::uint64_t finished = 0;  // by this thread

    for (int g = 0; g < games && !should_stop(opt, stats); ++g) {
        Position pos(START_FEN);

        if (!book.empty()) {
            opening.clear();
            const auto& line = book[rng.rand<std::uint64_t>() % book.size()];
            if (!apply_book_line(pos, line, opening)) continue;
            driver->clear();
        } else if (!random_opening(opt, pos, rng, *driver, last, opening, stats)) {
            continue;
        }

        // Each thread's first game is sampled, so a viewer has something to
        // show within a minute of the start.
        const bool sampled = sampleFile && finished % std::uint64_t(opt.sampleEvery) == 0;
        sampledPlies.clear();

        struct Pending {
            std::string fen;
            PackedPosition record;
            int score;
        };
        std::vector<Pending> pending;
        double result = -1.0;
        const char* reason = "ply cap";
        int decisiveFor = 0;
        int decisiveSign = 0;

        for (int ply = 0; ply < opt.maxPlies; ++ply) {
            result = terminal_result(pos, reason);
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
                reason = "adjudicated resign";
                stats.adjudicated.fetch_add(1, std::memory_order_relaxed);
                break;
            }

            if (sampled)
                sampledPlies.push_back(SampledPly{move_to_uci(best), pos.fen(), last.score,
                                                  last.mate, last.depth});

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
        const std::uint8_t packedResult = result == 1.0   ? PACKED_WHITE_WIN
                                          : result == 0.0 ? PACKED_BLACK_WIN
                                                          : PACKED_DRAW;

        records.clear();
        for (int n = 0; n < keep; ++n) {
            const std::size_t at = keep == int(pending.size())
                                       ? std::size_t(n)
                                       : std::size_t(double(n) * double(pending.size() - 1) /
                                                     double(keep - 1 ? keep - 1 : 1));
            if (opt.packed) {
                records.push_back(pending[at].record);
                records.back().result = packedResult;
            } else {
                samples.push_back(Sample{pending[at].fen, result, pending[at].score, id});
            }
        }

        if (opt.packed && !shard.write(records)) {
            stats.writeFailed.store(true, std::memory_order_relaxed);
            return;
        }

        const std::uint64_t number = stats.games.fetch_add(1, std::memory_order_relaxed) + 1;
        stats.positions.fetch_add(std::uint64_t(keep), std::memory_order_relaxed);
        if (result == 1.0)
            stats.whiteWins.fetch_add(1, std::memory_order_relaxed);
        else if (result == 0.0)
            stats.blackWins.fetch_add(1, std::memory_order_relaxed);
        else
            stats.draws.fetch_add(1, std::memory_order_relaxed);

        if (sampled)
            sampleFile.write(
                game_line(opt, stats.sampled.fetch_add(1, std::memory_order_relaxed), number,
                          opening, sampledPlies, result, reason, pos.fen()));
        ++finished;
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
        if (a == "--games") {
            ok = next(opt.games);
            opt.gamesGiven = true;
        } else if (a == "--positions")
            ok = next(opt.positions);
        else if (a == "--nodes")
            ok = next(opt.nodes);
        else if (a == "--threads")
            ok = next(opt.threads);
        else if (a == "--opening-plies")
            ok = next(opt.openingPlies);
        else if (a == "--opening-plies-max")
            ok = next(opt.openingPliesMax);
        else if (a == "--opening-max-score")
            ok = next(opt.openingMaxScore);
        else if (a == "--max-plies")
            ok = next(opt.maxPlies);
        else if (a == "--seed")
            ok = next(opt.seed);
        else if (a == "--book")
            ok = next(opt.book);
        else if (a == "--out")
            ok = next(opt.out);
        else if (a == "--net")
            ok = next(opt.net);
        else if (a == "--name")
            ok = next(opt.name);
        else if (a == "--sample-games")
            ok = next(opt.sampleGames);
        else if (a == "--sample-every")
            ok = next(opt.sampleEvery);
        else if (a == "--progress")
            ok = next(opt.progressSeconds);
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
    opt.sampleEvery = std::max(1, opt.sampleEvery);
    opt.progressSeconds = std::max(1, opt.progressSeconds);

    // --positions alone means as many games as it takes.
    if (opt.positions && !opt.gamesGiven) opt.games = INT_MAX;

    if (opt.name.empty()) {
        const std::string dir =
            std::filesystem::path(opt.net).parent_path().filename().string();
        opt.name = opt.net.empty() ? "classic" : dir.empty() ? "nnue" : dir;
    }
    return true;
}

void progress_line(std::ostream& out, const Stats& stats, double seconds) {
    const std::uint64_t positions = stats.positions.load();
    const double rate = seconds > 0 ? double(positions) / seconds : 0.0;
    out << "[" << std::setw(6) << std::lround(seconds) << "s] games " << stats.games.load()
        << "  positions " << positions << "  " << std::lround(rate) << " pos/s (" << std::fixed
        << std::setprecision(2) << rate * 3600.0 / 1e6 << "M/h)" << std::defaultfloat << "  W "
        << stats.whiteWins.load() << " D " << stats.draws.load() << " B "
        << stats.blackWins.load() << "  adjudicated " << stats.adjudicated.load()
        << "  openings rejected " << stats.openingRejects.load() << std::endl;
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

    if (!opt.net.empty()) {
        std::string error;
        if (!nnue::load(opt.net, error)) {
            out << "could not load " << opt.net << ": " << error << "\n";
            return 2;
        }
        out << "net " << opt.net << " (" << nnue::short_hash() << "), "
            << nnue::name(nnue::active_simd()) << ", games named " << opt.name << "\n";
    }

    std::vector<Shard> shards(opt.threads);
    if (opt.packed) {
        std::error_code ec;
        std::filesystem::create_directories(opt.out, ec);
        if (!std::filesystem::is_directory(opt.out)) {
            out << "--out must be a directory in packed mode: " << opt.out << "\n";
            return 2;
        }
        // A shard is never appended to by a second run: that would put two
        // runs' games in one file with nothing to tell them apart. A restart
        // takes a new seed, which is also what stops it replaying the same
        // games.
        for (int t = 0; t < opt.threads; ++t) {
            shards[t].path = shard_path(opt, t);
            if (std::filesystem::exists(shards[t].path)) {
                out << shards[t].path << " already exists; use another --seed\n";
                return 2;
            }
        }
    }

    SampleFile sampleFile;
    if (!opt.sampleGames.empty()) {
        if (!sampleFile.open(opt.sampleGames)) {
            out << "could not open " << opt.sampleGames << "\n";
            return 2;
        }
        std::ostringstream header;
        header << "{\"type\": \"match\", \"a\": " << quoted(opt.name)
               << ", \"b\": " << quoted(opt.name) << ", \"go\": \"datagen nodes " << opt.nodes
               << "\", \"pairs\": 0, \"source\": \"datagen\", \"seed\": " << opt.seed
               << ", \"started\": " << std::fixed << std::setprecision(3) << unix_time() << "}";
        sampleFile.write(header.str());
    }

    out << "datagen: ";
    if (opt.games == INT_MAX)
        out << opt.positions << " positions";
    else
        out << opt.games << " games" << (opt.positions ? " or " : "");
    if (opt.positions && opt.games != INT_MAX) out << opt.positions << " positions";
    out << ", " << opt.nodes << " nodes/move, " << opt.threads << " threads, seed " << opt.seed
        << " -> " << opt.out << (opt.packed ? " (one shard per thread)" : "") << std::endl;

    Stats stats;
    std::vector<std::vector<Sample>> perThread(opt.threads);
    std::vector<std::thread> workers;
    std::atomic<int> running{opt.threads};

    stopRequested.store(false);
    const auto oldInt = std::signal(SIGINT, request_stop);
    const auto oldTerm = std::signal(SIGTERM, request_stop);
    const auto oldHup = std::signal(SIGHUP, request_stop);

    const auto start = std::chrono::steady_clock::now();
    auto seconds = [&start] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };

    for (int t = 0; t < opt.threads; ++t) {
        // The remainder goes to the first few threads, so `--games 10
        // --threads 4` plays ten games and not eight.
        const int share = opt.games == INT_MAX
                              ? INT_MAX
                              : opt.games / opt.threads + (t < opt.games % opt.threads ? 1 : 0);
        workers.emplace_back([&, t, share] {
            play_games(opt, t, share, book, perThread[t], shards[t], sampleFile, stats);
            running.fetch_sub(1);
        });
    }

    // Progress, from this thread only, so the lines never interleave.
    double nextReport = opt.progressSeconds;
    bool stopNoted = false;
    while (running.load() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (stopRequested.load() && !stopNoted) {
            out << "stop requested: finishing the games in progress" << std::endl;
            stopNoted = true;
        }
        if (seconds() >= nextReport) {
            progress_line(out, stats, seconds());
            nextReport += opt.progressSeconds;
        }
    }

    for (std::thread& w : workers) w.join();

    std::signal(SIGINT, oldInt);
    std::signal(SIGTERM, oldTerm);
    std::signal(SIGHUP, oldHup);

    std::uint64_t written = 0;

    if (opt.packed) {
        written = stats.positions.load();
        for (Shard& s : shards) s.file.close();
        if (stats.writeFailed.load()) {
            out << "could not write a shard in " << opt.out << "\n";
            return 1;
        }
    } else {
        std::ofstream file(opt.out);
        if (!file) {
            out << "could not write " << opt.out << "\n";
            return 1;
        }

        file << "# Horizon self-play, "
             << (opt.games == INT_MAX ? stats.games.load() : std::uint64_t(opt.games))
             << " games at " << opt.nodes << " nodes/move\n";
        file << "# <fen> ; <result> ; <search score> ; <game id>"
                "   (result and score from White's point of view)\n";

        for (const auto& chunk : perThread)
            for (const Sample& s : chunk) {
                file << s.fen << " ; " << s.result << " ; " << s.score << " ; " << s.game
                     << "\n";
                ++written;
            }
    }

    const double elapsed = seconds();
    const std::uint64_t games = stats.games.load();
    const std::uint64_t w = stats.whiteWins.load(), d = stats.draws.load(),
                        b = stats.blackWins.load();

    if (sampleFile)
        sampleFile.write("{\"type\": \"end\", \"summary\": \"" + std::to_string(games) +
                         " games, W " + std::to_string(w) + " D " + std::to_string(d) + " B " +
                         std::to_string(b) + "\", \"time\": " + std::to_string(unix_time()) +
                         "}");

    out << std::fixed << std::setprecision(1) << "\n"
        << (stopRequested.load() ? "stopped: " : "") << games << " games in " << elapsed << "s"
        << "  (" << (elapsed > 0 ? double(games) / elapsed : 0.0) << " games/s)\n"
        << "  W " << w << "  D " << d << "  B " << b << "   adjudicated "
        << stats.adjudicated.load() << "\n"
        << "  " << written << " positions written ("
        << (games ? double(written) / double(games) : 0.0) << " per game, at most "
        << opt.perGame << ")\n"
        << "  " << (elapsed > 0 ? double(written) / elapsed : 0.0)
        << " positions/s, White scores "
        << (games ? 100.0 * (double(w) + 0.5 * double(d)) / double(games) : 0.0) << "%, "
        << stats.openingRejects.load() << " openings rejected, " << stats.sampled.load()
        << " games sampled" << std::defaultfloat << std::endl;

    return 0;
}

}  // namespace horizon::tools
