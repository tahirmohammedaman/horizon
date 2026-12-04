// `horizon epd`: run a test suite of positions with known best moves.
//
//   horizon epd tests/epd/wac.epd --movetime 1000
//   horizon epd tests/epd/eret.epd --movetime 5000 --net nets/gen2/final.hnn
//
// Each line is EPD: four FEN fields, then operations, of which this reads
// `bm` (best moves: the search must play one of them), `am` (avoid moves:
// it must play none of them) and `id`. The moves are SAN, and SAN is parsed
// the only way this project allows (D5): by spelling every legal move with
// move_to_san and comparing. A move no legal move spells is reported and
// the position counted as not run, never guessed at.
//
// Every position gets a fresh hash table and history, so a result does not
// depend on what came before it in the file. One line per position, then a
// summary; `--out FILE` writes the same lines to a file as well.
//
// "Found at" is the elapsed time of the info line from which the engine's
// best move was a solution and stayed one to the end of the search: the
// time a slower clock would have needed. "-" when it was never stable.

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/nnue.h"
#include "horizon/notation.h"
#include "horizon/position.h"
#include "horizon/search.h"

#include "tools.h"

namespace horizon::tools {

namespace {

// Check, mate and annotation marks say nothing about which move is meant,
// and suites write a promotion both ways ("e8=N", "e8N"; ERET 089).
std::string bare_san(std::string san) {
    std::erase_if(
        san, [](char c) { return c == '+' || c == '#' || c == '!' || c == '?' || c == '='; });
    return san;
}

struct EpdEntry {
    std::string fen;
    std::string id;
    std::vector<std::string> best;  // SAN as written
    std::vector<std::string> avoid;
    int lineNo = 0;
};

// The operations after the FEN: `opcode operand... ;` each. Quoted operands
// (the id) can hold spaces and semicolons. Operands are separated by spaces,
// as the EPD standard says, or by commas, as some suites write them
// ("bm dxe5, Nf3"; ERET 011).
bool parse_epd_line(const std::string& line, EpdEntry& e) {
    std::istringstream is(line);
    std::string f[4];
    for (std::string& s : f)
        if (!(is >> s)) return false;
    e.fen = f[0] + " " + f[1] + " " + f[2] + " " + f[3] + " 0 1";

    std::string rest;
    std::getline(is, rest);

    std::size_t i = 0;
    while (i < rest.size()) {
        while (i < rest.size() && (rest[i] == ' ' || rest[i] == '\t' || rest[i] == '\r')) ++i;
        if (i >= rest.size()) break;

        std::size_t j = i;
        while (j < rest.size() && rest[j] != ' ' && rest[j] != ';') ++j;
        const std::string opcode = rest.substr(i, j - i);

        std::vector<std::string> operands;
        std::string cur;
        bool quoted = false;
        for (i = j; i < rest.size(); ++i) {
            const char c = rest[i];
            if (c == '"') {
                quoted = !quoted;
            } else if (!quoted && c == ';') {
                ++i;
                break;
            } else if (!quoted && (c == ' ' || c == '\t' || c == '\r' || c == ',')) {
                if (!cur.empty()) operands.push_back(cur), cur.clear();
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) operands.push_back(cur);

        if (opcode == "bm")
            e.best = operands;
        else if (opcode == "am")
            e.avoid = operands;
        else if (opcode == "id" && !operands.empty())
            e.id = operands.front();
    }
    return !e.best.empty() || !e.avoid.empty();
}

// Every legal move whose SAN is `san`. Empty if none; more than one would be
// a SAN that fails to disambiguate, which move_to_san never produces.
Move san_to_move(Position& pos, const std::string& san) {
    const std::string want = bare_san(san);
    for (const ExtMove& em : MoveList<LEGAL>(pos))
        if (bare_san(move_to_san(pos, em.move)) == want) return em.move;
    return Move::none();
}

}  // namespace

int epd(const std::vector<std::string>& args, std::ostream& out) {
    std::string file, net, outFile;
    std::int64_t movetime = 1000;
    std::size_t hashMb = 64;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        const bool hasValue = i + 1 < args.size();
        if (a == "--movetime" && hasValue)
            movetime = std::stoll(args[++i]);
        else if (a == "--net" && hasValue)
            net = args[++i];
        else if (a == "--hash" && hasValue)
            hashMb = std::stoul(args[++i]);
        else if (a == "--out" && hasValue)
            outFile = args[++i];
        else if (file.empty() && a.rfind("--", 0) != 0)
            file = a;
        else {
            out << "usage: horizon epd FILE [--movetime MS] [--net FILE.hnn] [--hash MB] "
                   "[--out FILE]\n";
            return 1;
        }
    }
    if (file.empty()) {
        out << "usage: horizon epd FILE [--movetime MS] [--net FILE.hnn] [--hash MB] [--out "
               "FILE]\n";
        return 1;
    }

    std::ifstream in(file);
    if (!in) {
        out << "could not open " << file << "\n";
        return 2;
    }

    std::ofstream log;
    if (!outFile.empty()) {
        log.open(outFile);
        if (!log) {
            out << "could not write " << outFile << "\n";
            return 2;
        }
    }
    auto emit = [&](const std::string& s) {
        out << s << std::flush;
        if (log) log << s << std::flush;
    };

    if (!net.empty()) {
        std::string error;
        if (!nnue::load(net, error)) {
            out << "could not load " << net << ": " << error << "\n";
            return 2;
        }
    }

    auto driver =
        search::make_search(net.empty() ? search::EvalMode::Classic : search::EvalMode::Nnue);
    driver->set_hash_size(hashMb);

    {
        std::ostringstream head;
        head << "epd " << file << ", movetime " << movetime << " ms, hash " << hashMb
             << " MB, eval "
             << (net.empty() ? std::string("Classic")
                             : "NNUE " + net + " (" + nnue::short_hash() + ", " +
                                   nnue::name(nnue::active_simd()) + ")")
             << "\n";
        emit(head.str());
    }

    int total = 0, solved = 0, skipped = 0;
    std::int64_t foundSum = 0;
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find_first_not_of(" \t") == std::string::npos) continue;

        EpdEntry e;
        e.lineNo = lineNo;
        if (!parse_epd_line(line, e)) {
            emit("line " + std::to_string(lineNo) + ": no bm or am, skipped\n");
            ++skipped;
            continue;
        }
        if (e.id.empty()) e.id = "line " + std::to_string(lineNo);

        Position pos;
        try {
            pos.set(e.fen);
        } catch (const std::exception& ex) {
            emit(e.id + ": bad FEN (" + ex.what() + "), skipped\n");
            ++skipped;
            continue;
        }

        std::vector<Move> best, avoid;
        bool unparsed = false;
        for (const std::string& s : e.best) {
            const Move m = san_to_move(pos, s);
            if (!m) unparsed = true;
            best.push_back(m);
        }
        for (const std::string& s : e.avoid) {
            const Move m = san_to_move(pos, s);
            if (!m) unparsed = true;
            avoid.push_back(m);
        }
        if (unparsed) {
            emit(e.id + ": a solution is not a legal move here, skipped\n");
            ++skipped;
            continue;
        }

        auto isSolution = [&](Move m) {
            if (!best.empty()) return std::find(best.begin(), best.end(), m) != best.end();
            return std::find(avoid.begin(), avoid.end(), m) == avoid.end();
        };

        // The time from which the best move was a solution and stayed one.
        std::int64_t foundAt = -1;
        int depth = 0;
        Value score = VALUE_ZERO;
        bool mate = false;
        driver->set_info_handler([&](const search::SearchInfo& si) {
            if (si.pv.empty()) return;
            if (isSolution(si.pv.front())) {
                if (foundAt < 0) foundAt = si.elapsedMs;
            } else {
                foundAt = -1;
            }
            depth = si.depth;
            score = si.score;
            mate = si.mate;
        });

        driver->clear();
        search::Limits limits;
        limits.movetime = movetime;
        const Move played = driver->search(pos, limits);

        const bool ok = played && isSolution(played);
        if (!ok) foundAt = -1;
        ++total;
        if (ok) {
            ++solved;
            foundSum += foundAt < 0 ? movetime : foundAt;
        }

        Position copy(pos);
        std::ostringstream ss;
        ss << std::left << std::setw(26) << e.id << (ok ? " ok   " : " MISS ") << std::setw(8)
           << (played ? move_to_san(copy, played) : std::string("(none)")) << " "
           << (e.best.empty() ? "am" : "bm");
        for (const std::string& s : e.best.empty() ? e.avoid : e.best) ss << ' ' << s;
        ss << "  depth " << depth << " score " << (mate ? "mate " : "cp ") << score << " found "
           << (ok && foundAt >= 0 ? std::to_string(foundAt) + " ms" : std::string("-")) << "\n";
        emit(ss.str());
    }

    std::ostringstream sum;
    sum << "solved " << solved << " / " << total;
    if (skipped) sum << " (" << skipped << " skipped)";
    if (solved) sum << ", mean time to a stable solution " << foundSum / solved << " ms";
    sum << "\n";
    emit(sum.str());

    return 0;
}

}  // namespace horizon::tools
