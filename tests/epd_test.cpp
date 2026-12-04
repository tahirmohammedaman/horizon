// `horizon epd`: the suite runner's parsing and scoring, on positions with
// one obvious answer, at a short movetime.

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "tools.h"

using namespace horizon;

TEST_CASE("epd runner: bm, am, quoted ids, and a solution that is not a legal move") {
    const auto path = std::filesystem::temp_directory_path() / "horizon_epd_test.epd";
    {
        std::ofstream f(path);
        // Mate in one, written with its "#".
        f << "rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq - bm Qh4#; "
             "id \"fool's mate - Qh4\";\r\n";
        // Kg2 stalemates a won position: anything else passes.
        f << "k7/8/1Q6/8/8/8/8/6K1 w - - am Kg2; id \"no stalemate\";\n";
        f << "\n";
        // Comma-separated solutions, and a promotion written without "=".
        f << "8/4P3/8/8/8/8/k7/2K5 w - - bm e8N, e8Q; id \"commas\";\n";
        // Qh5 is not legal here; the position is skipped, never guessed at.
        f << "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - bm Qh5; id \"bad san\";\n";
    }

    std::ostringstream out;
    const int code = tools::epd({path.string(), "--movetime", "50", "--hash", "4"}, out);
    const std::string s = out.str();
    CAPTURE(s);

    CHECK(code == 0);
    CHECK(s.find("fool's mate - Qh4          ok   Qh4#") != std::string::npos);
    CHECK(s.find("no stalemate               ok") != std::string::npos);
    CHECK(s.find("bad san: a solution is not a legal move here, skipped") != std::string::npos);
    CHECK(s.find("commas                     ok   e8=Q") != std::string::npos);
    CHECK(s.find("solved 3 / 3 (1 skipped)") != std::string::npos);

    std::filesystem::remove(path);
}

TEST_CASE("epd runner: a missing file and bad arguments are errors") {
    std::ostringstream out;
    CHECK(tools::epd({"/nonexistent/suite.epd"}, out) == 2);
    CHECK(tools::epd({}, out) == 1);
    CHECK(tools::epd({"a.epd", "--bogus"}, out) == 1);
}
