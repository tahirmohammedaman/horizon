// Loading a `.hnn` file, and the from-scratch evaluation.
//
// File layout, little-endian, written by `train/export.py`:
//
//     char   magic[4]        "HZNN"
//     u32    version         1
//     u32    features        768
//     u32    hidden          512
//     u32    outputBuckets   1
//     u32    qa, qb, scale   255, 64, 400
//     u32    descLength
//     char   description[descLength]
//     i16    ftWeights[features * hidden]   feature-major
//     i16    ftBias[hidden]
//     i16    outWeights[2 * hidden]         side to move first
//     i32    outBias
//
// Every header field is checked against what this build was compiled for,
// and the file must end exactly where the payload does. A net for a
// different architecture that loaded anyway would evaluate every position
// wrongly and plausibly, which is the failure SPEC 8.3 warns is "brutal to
// diagnose from the outside".

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <mutex>
#include <sstream>

#include "horizon/nnue.h"

#include "features.h"
#include "simd.h"

namespace horizon::nnue {

namespace {

std::mutex netMutex;
std::shared_ptr<const Network> current;
NetInfo currentInfo;

constexpr std::uint32_t VERSION = 1;

// An output weight above this in magnitude would overflow the int16 product
// in `screlu_dot` (QA * 128 = 32640 < 32767). The trainer clips to well
// inside it; a file that breaks it came from somewhere else.
constexpr int MAX_OUT_WEIGHT = 128;

std::uint64_t fnv1a(const std::string& bytes) {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (unsigned char c : bytes) {
        h ^= c;
        h *= 0x100000001b3ULL;
    }
    return h;
}

class Reader {
public:
    explicit Reader(const std::string& bytes) : bytes_(bytes) {}

    template <typename T>
    bool read(T* out, std::size_t count = 1) {
        const std::size_t n = sizeof(T) * count;
        if (pos_ + n > bytes_.size()) return false;
        std::memcpy(out, bytes_.data() + pos_, n);
        pos_ += n;
        return true;
    }

    bool done() const { return pos_ == bytes_.size(); }

private:
    const std::string& bytes_;
    std::size_t pos_ = 0;
};

}  // namespace

bool load(const std::string& path, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "could not open " + path;
        return false;
    }
    const std::string bytes((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());

    Reader r(bytes);
    char magic[4];
    std::uint32_t header[8];
    if (!r.read(magic, 4) || std::memcmp(magic, "HZNN", 4) != 0) {
        error = path + " is not a Horizon network (bad magic)";
        return false;
    }
    if (!r.read(header, 8)) {
        error = path + " is truncated in its header";
        return false;
    }

    const std::uint32_t expected[7] = {VERSION, FEATURES, HIDDEN, 1, QA, QB, SCALE};
    static constexpr const char* Field[7] = {"version", "features", "hidden", "output buckets",
                                             "QA",      "QB",       "scale"};
    for (int i = 0; i < 7; ++i)
        if (header[i] != expected[i]) {
            error = path + ": " + Field[i] + " is " + std::to_string(header[i]) +
                    ", this build expects " + std::to_string(expected[i]);
            return false;
        }

    std::string description(header[7], '\0');
    auto net = std::make_unique<Network>();

    if (!r.read(description.data(), description.size()) ||
        !r.read(net->ftWeights, FEATURES * HIDDEN) || !r.read(net->ftBias, HIDDEN) ||
        !r.read(net->outWeights, 2 * HIDDEN) || !r.read(&net->outBias)) {
        error = path + " is truncated";
        return false;
    }
    if (!r.done()) {
        error = path + " has trailing bytes; it is not the architecture its header claims";
        return false;
    }

    for (std::int16_t w : net->outWeights)
        if (std::abs(int(w)) > MAX_OUT_WEIGHT) {
            error = path + ": an output weight of " + std::to_string(w) +
                    " would overflow the int16 product; the trainer clips to +-" +
                    std::to_string(MAX_OUT_WEIGHT);
            return false;
        }

    install(std::move(net), NetInfo{path, description, fnv1a(bytes)});
    return true;
}

void install(std::unique_ptr<Network> net, const NetInfo& info) {
    const std::lock_guard<std::mutex> lock(netMutex);
    current = std::move(net);
    currentInfo = info;
}

std::shared_ptr<const Network> network() {
    const std::lock_guard<std::mutex> lock(netMutex);
    return current;
}

NetInfo info() {
    const std::lock_guard<std::mutex> lock(netMutex);
    return currentInfo;
}

std::string short_hash() {
    std::ostringstream os;
    os << std::hex << std::setw(8) << std::setfill('0') << (info().hash >> 32);
    return os.str();
}

Value output(const Network& net, const std::int16_t* us, const std::int16_t* them) {
    const Kernels& k = kernels();
    const std::int64_t sum = std::int64_t(k.screlu_dot(us, net.outWeights)) +
                             std::int64_t(k.screlu_dot(them, net.outWeights + HIDDEN));

    // `sum` is in units of QA * QA * QB; one division by QA brings it to the
    // bias's QA * QB, and the scale takes it to centipawns.
    const std::int64_t out = sum / QA + net.outBias;
    const std::int64_t cp = out * SCALE / (QA * QB);

    return Value(
        std::clamp<std::int64_t>(cp, VALUE_MATED_IN_MAX_PLY + 1, VALUE_MATE_IN_MAX_PLY - 1));
}

void refresh(const Network& net, const Position& pos, Color perspective, std::int16_t* acc) {
    const std::int16_t* cols[MAX_COLUMNS];
    int n = 0;

    for (Bitboard b = pos.pieces(); b;) {
        const Square s = pop_lsb(b);
        cols[n++] = net.ftWeights + feature(perspective, pos.piece_on(s), s) * HIDDEN;
    }

    kernels().update(acc, net.ftBias, cols, n, nullptr, 0);
}

Value evaluate_full(const Network& net, const Position& pos) {
    alignas(64) std::int16_t acc[COLOR_NB][HIDDEN];
    refresh(net, pos, WHITE, acc[WHITE]);
    refresh(net, pos, BLACK, acc[BLACK]);

    const Color us = pos.side_to_move();
    return output(net, acc[us], acc[~us]);
}

}  // namespace horizon::nnue
