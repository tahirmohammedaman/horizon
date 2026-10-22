// `horizon pack`: turn scored positions from anywhere else into training
// records, and `horizon unpack`: turn records back into text.
//
// The Lichess evaluation database is JSON, and reading JSON is Python's job.
// But three of the filters SPEC 8.2 asks for are questions about the rules
// -- is the side to move in check, is the best move a capture, is it a
// promotion -- and D5 says the engine is the only thing that answers those.
// So the split is: `train/extract_lichess.py` decompresses and parses, and
// pipes one line per position into this, which decides and packs.
//
// Input, one position per line:
//
//     <fen> ; <score> ; <best move or -> [; <result>]
//
// `score` is centipawns from White's side. `result` is 1, 0.5 or 0 from
// White's side; without it the record's result is "unknown", which the
// trainer reads as "train on the score alone" (an evaluation database has
// no games behind it). Lines starting with `#` are skipped.
//
// Every rejected line is counted by reason and the counts are printed,
// because a filter that silently drops 60% of the input is a finding.

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/movegen.h"
#include "horizon/notation.h"
#include "horizon/packed.h"
#include "horizon/position.h"

#include "tools.h"

namespace horizon::tools {

namespace {

struct Counts {
    std::uint64_t read = 0, written = 0;
    std::uint64_t malformed = 0, badFen = 0, badMove = 0, tooMany = 0;
    std::uint64_t inCheck = 0, noisy = 0, fewPieces = 0, bigScore = 0;
};

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> out;
    std::istringstream is(line);
    for (std::string f; std::getline(is, f, ';');) out.push_back(trim(f));
    return out;
}

}  // namespace

int pack(const std::vector<std::string>& args, std::ostream& out) {
    std::string input = "-", output;
    int minPieces = 6;
    int maxScore = 3000;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        const bool hasValue = i + 1 < args.size();
        if (a == "--in" && hasValue)
            input = args[++i];
        else if (a == "--out" && hasValue)
            output = args[++i];
        else if (a == "--min-pieces" && hasValue)
            minPieces = std::stoi(args[++i]);
        else if (a == "--max-score" && hasValue)
            maxScore = std::stoi(args[++i]);
        else {
            out << "unknown or incomplete option: " << a << "\n";
            output.clear();
            break;
        }
    }

    if (output.empty()) {
        out << "usage: horizon pack --out <file.bin> [--in <file> | -] [--min-pieces N]\n"
               "                    [--max-score CP]\n"
               "  reads  <fen> ; <score> ; <best move or -> [; <result>]  per line\n";
        return 2;
    }

    std::ifstream file;
    if (input != "-") {
        file.open(input);
        if (!file) {
            out << "could not open " << input << "\n";
            return 1;
        }
    }
    std::istream& in = input == "-" ? std::cin : file;

    std::ofstream sink(output, std::ios::binary);
    if (!sink) {
        out << "could not write " << output << "\n";
        return 1;
    }

    Counts c;
    Position pos;

    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        ++c.read;

        const std::vector<std::string> f = fields(line);
        if (f.size() < 3) {
            ++c.malformed;
            continue;
        }

        int score = 0;
        double result = -1.0;
        try {
            score = std::stoi(f[1]);
            if (f.size() >= 4) result = std::stod(f[3]);
        } catch (const std::exception&) {
            ++c.malformed;
            continue;
        }

        // Counted apart from a malformed line because in practice it is
        // something else: the Lichess database holds Chess960 positions,
        // whose castling rights name rooks that are not in the corners, and
        // this engine plays standard chess.
        try {
            pos.set(f[0]);
        } catch (const std::exception&) {
            ++c.badFen;
            continue;
        }

        // Not a filter but a limit of the record: one nibble per piece, and
        // room for 32. Only an analysis-board position has more.
        if (popcount(pos.pieces()) > PACKED_MAX_PIECES) {
            ++c.tooMany;
            continue;
        }

        // Filters, cheapest first. See SPEC 8.2 for why each exists; they
        // are the same three datagen applies to its own games.
        if (std::abs(score) > maxScore) {
            ++c.bigScore;
            continue;
        }
        if (popcount(pos.pieces()) < minPieces) {
            ++c.fewPieces;
            continue;
        }
        if (pos.checkers()) {
            ++c.inCheck;
            continue;
        }
        if (f[2] != "-") {
            const Move m = uci_to_move(pos, f[2]);
            if (m == Move::none()) {
                ++c.badMove;
                continue;
            }
            if (pos.capture(m) || m.type_of() == PROMOTION) {
                ++c.noisy;
                continue;
            }
        }

        const std::uint8_t r = result < 0.0    ? PACKED_UNKNOWN
                               : result > 0.75 ? PACKED_WHITE_WIN
                               : result < 0.25 ? PACKED_BLACK_WIN
                                               : PACKED_DRAW;

        const PackedPosition rec = horizon::pack(pos, score, r);
        sink.write(reinterpret_cast<const char*>(&rec), sizeof(rec));
        ++c.written;
    }

    auto pct = [&](std::uint64_t n) {
        std::ostringstream os;
        os.precision(3);
        os << (c.read ? 100.0 * double(n) / double(c.read) : 0.0) << "%";
        return os.str();
    };

    out << c.read << " read, " << c.written << " written (" << pct(c.written) << ")\n"
        << "  dropped: in check " << c.inCheck << ", capture or promotion " << c.noisy
        << ", fewer than " << minPieces << " pieces " << c.fewPieces << ", |score| > "
        << maxScore << " " << c.bigScore << "\n"
        << "  rejected: malformed " << c.malformed << ", FEN refused (e.g. Chess960) "
        << c.badFen << ", more than " << PACKED_MAX_PIECES << " pieces " << c.tooMany
        << ", illegal move " << c.badMove << "\n";

    return 0;
}

int unpack(const std::vector<std::string>& args, std::ostream& out) {
    if (args.empty()) {
        out << "usage: horizon unpack <file.bin> [count]\n"
               "  prints  <fen> ; <score> ; <result>  per record, White's side\n";
        return 2;
    }

    std::ifstream file(args[0], std::ios::binary);
    if (!file) {
        out << "could not open " << args[0] << "\n";
        return 1;
    }

    const long long limit = args.size() > 1 ? std::stoll(args[1]) : -1;
    static constexpr const char* Result[] = {"0", "0.5", "1", "?"};

    PackedPosition rec;
    for (long long n = 0; limit < 0 || n < limit; ++n) {
        if (!file.read(reinterpret_cast<char*>(&rec), sizeof(rec))) break;
        out << unpack_fen(rec) << " ; " << rec.score << " ; " << Result[rec.result & 3] << "\n";
    }

    return 0;
}

}  // namespace horizon::tools
