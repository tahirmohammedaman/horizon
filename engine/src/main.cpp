// Entry point.
//
// With no arguments this is a UCI engine reading from stdin. With arguments it
// runs a one-shot command -- `horizon bench`, `horizon perft 6` -- which is
// what CI and the test harness use.

#include <iostream>
#include <string>
#include <vector>

#include "horizon/bitboard.h"
#include "horizon/uci.h"
#include "horizon/version.h"

int main(int argc, char* argv[]) {
    // Every table in the engine is built here; nothing below works without it.
    horizon::bitboards::init();

    std::ios_base::sync_with_stdio(false);

    const std::vector<std::string> args(argv + 1, argv + argc);

    if (!args.empty()) {
        const int code = horizon::uci::run_command(args, std::cout);
        if (code >= 0) return code;

        std::cerr << "unrecognised command: " << args[0] << "\n"
                  << "usage: horizon [bench [depth] | perft <depth> [fen]]\n"
                  << "       horizon            (UCI protocol on stdin)\n";
        return 1;
    }

    std::cout << horizon::engine_id() << " (" << horizon::sliding_attack_backend() << ")"
              << std::endl;

    horizon::uci::loop(std::cin, std::cout);
    return 0;
}
