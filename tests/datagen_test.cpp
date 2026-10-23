// datagen_test: self-play data generation (`horizon datagen`).
//
// What the trainer relies on: a shard holds whole 32-byte records and
// nothing else, every record from a game carries that game's result, no
// record is a position in check, and the report counts what was written.
// What the viewer relies on: --sample-games is JSON lines in the format
// `run_match.py --games` writes. The Classic case runs everywhere; the NNUE
// case needs the parity fixture's net and passes vacuously without it, like
// nnue_parity_test.

#include <doctest/doctest.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "horizon/packed.h"
#include "horizon/position.h"

#include "tools.h"

using namespace horizon;

#ifndef HORIZON_PARITY_DIR
#define HORIZON_PARITY_DIR "data/parity"
#endif

namespace {

namespace fs = std::filesystem;

struct Run {
    int code;
    std::string report;
};

Run datagen(const std::vector<std::string>& args) {
    std::ostringstream out;
    const int code = tools::datagen(args, out);
    return {code, out.str()};
}

fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / ("horizon_datagen_test_" + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::vector<PackedPosition> read_shards(const fs::path& dir) {
    std::vector<PackedPosition> records;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() != ".bin") continue;
        const auto size = fs::file_size(entry.path());
        CHECK_MESSAGE(size % sizeof(PackedPosition) == 0, entry.path().string());
        CHECK_MESSAGE(size > 0, "empty shard " << entry.path().string());

        std::ifstream f(entry.path(), std::ios::binary);
        std::vector<PackedPosition> chunk(size / sizeof(PackedPosition));
        f.read(reinterpret_cast<char*>(chunk.data()), std::streamsize(size));
        records.insert(records.end(), chunk.begin(), chunk.end());
    }
    return records;
}

// "  N positions written (" from the report.
std::uint64_t reported_positions(const std::string& report) {
    const auto at = report.find(" positions written");
    REQUIRE(at != std::string::npos);
    const auto from = report.rfind(' ', at - 1) + 1;
    return std::stoull(report.substr(from, at - from));
}

void check_records(const std::vector<PackedPosition>& records) {
    for (const PackedPosition& r : records) {
        CHECK(r.result <= PACKED_WHITE_WIN);  // a game's, never "unknown"
        CHECK(std::abs(r.score) <= 1500);
        const Position pos(unpack_fen(r));
        CHECK_MESSAGE(!pos.checkers(), unpack_fen(r));
    }
}

std::vector<std::string> lines_of(const fs::path& path) {
    std::vector<std::string> lines;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) lines.push_back(line);
    return lines;
}

// Runs a small packed self-play and checks everything the trainer and the
// viewer depend on. `extra` picks the evaluation.
void check_self_play(const std::string& name, const std::vector<std::string>& extra) {
    const fs::path dir = fresh_dir(name);
    const fs::path shards = dir / "shards";
    const fs::path sample = dir / "games.jsonl";

    std::vector<std::string> args = {"--games",
                                     "6",
                                     "--nodes",
                                     "400",
                                     "--threads",
                                     "2",
                                     "--seed",
                                     "5",
                                     "--per-game",
                                     "0",
                                     "--format",
                                     "packed",
                                     "--opening-plies-max",
                                     "10",
                                     "--opening-max-score",
                                     "150",
                                     "--sample-games",
                                     sample.string(),
                                     "--sample-every",
                                     "2",
                                     "--out",
                                     shards.string()};
    args.insert(args.end(), extra.begin(), extra.end());

    const Run run = datagen(args);
    INFO(run.report);
    REQUIRE(run.code == 0);
    CHECK(run.report.find("6 games in") != std::string::npos);

    CHECK(fs::exists(shards / "t00-s5.bin"));
    CHECK(fs::exists(shards / "t01-s5.bin"));
    const std::vector<PackedPosition> records = read_shards(shards);
    CHECK(records.size() == reported_positions(run.report));
    CHECK(records.size() > 0);
    check_records(records);

    // Three games each, one in two sampled: games 1 and 3 of each thread.
    const std::vector<std::string> lines = lines_of(sample);
    REQUIRE(lines.size() == 1 + 4 + 1);
    CHECK(lines.front().rfind("{\"type\": \"match\"", 0) == 0);
    CHECK(lines.back().rfind("{\"type\": \"end\"", 0) == 0);
    for (std::size_t i = 1; i + 1 < lines.size(); ++i) {
        const std::string& g = lines[i];
        CHECK(g.rfind("{\"type\": \"game\"", 0) == 0);
        for (const char* key : {"\"opening\": [\"", "\"moves\": [\"", "\"fens\": [\"",
                                "\"scores\": [", "\"mates\": [", "\"depths\": [",
                                "\"result\": \"", "\"reason\": \"", "\"final_fen\": \""})
            CHECK_MESSAGE(g.find(key) != std::string::npos, key);
    }

    // A second run into the same directory with the same seed would mix two
    // runs in one shard; it is refused.
    const Run again = datagen(args);
    CHECK(again.code == 2);
    CHECK(again.report.find("already exists") != std::string::npos);

    fs::remove_all(dir);
}

}  // namespace

TEST_CASE("datagen - Classic self-play streams whole games into per-thread shards") {
    check_self_play("classic", {});
}

TEST_CASE("datagen - NNUE self-play with the parity fixture's net") {
    const fs::path net = fs::path(HORIZON_PARITY_DIR) / "net.hnn";
    if (!fs::exists(net)) {
        MESSAGE("SKIPPED: no net at " << net.string());
        return;
    }
    check_self_play("nnue", {"--net", net.string()});
}

TEST_CASE("datagen - a net that cannot be loaded is refused") {
    const fs::path dir = fresh_dir("badnet");
    const Run run = datagen({"--net", (dir / "missing.hnn").string(), "--format", "packed",
                             "--out", (dir / "shards").string()});
    CHECK(run.code == 2);
    CHECK(!fs::exists(dir / "shards"));
    fs::remove_all(dir);
}

TEST_CASE("datagen - --positions stops the run once that many are written") {
    const fs::path dir = fresh_dir("positions");
    const Run run =
        datagen({"--positions", "150", "--nodes", "300", "--threads", "2", "--per-game", "0",
                 "--format", "packed", "--out", (dir / "shards").string()});
    INFO(run.report);
    REQUIRE(run.code == 0);

    // Games in progress when the count is reached are finished and kept, so
    // the run can go over by up to one game per thread, never under.
    const std::uint64_t written = reported_positions(run.report);
    CHECK(written >= 150);
    CHECK(written < 150 + 2 * 400);
    CHECK(read_shards(dir / "shards").size() == written);
    fs::remove_all(dir);
}
