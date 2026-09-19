// The UCI protocol loop, plus the non-protocol commands that make the engine
// usable from a shell: `bench`, `perft`, `d` and `eval`.
//
// This is the only place where a mode is chosen (D4): one binary, with the
// evaluation selected by option, so the test harness configures an engine with
// a config row rather than a different executable.

#ifndef HORIZON_UCI_H
#define HORIZON_UCI_H

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace horizon::uci {

// Reads commands from `in` until `quit` or end of input.
void loop(std::istream& in, std::ostream& out);

// `argv[1]` onwards, for one-shot invocations like `horizon bench 12`.
// Returns the process exit code, or -1 when the arguments are not a command
// (in which case the caller should start the protocol loop).
int run_command(const std::vector<std::string>& args, std::ostream& out);

struct BenchResult {
    std::uint64_t nodes = 0;
    std::int64_t elapsedMs = 0;
};

// The node-count signature. A patch that changes this number changed the
// search's behaviour; one that does not is a pure speed change. Every commit
// touching search is expected to quote it.
BenchResult bench(int depth, std::ostream& out);

}  // namespace horizon::uci

#endif  // HORIZON_UCI_H
