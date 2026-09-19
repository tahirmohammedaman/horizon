// Entry point.
//
// Placeholder until the UCI protocol loop lands in M3. For now it initialises
// the precomputed tables and reports the build configuration, which is enough
// to confirm a working build and to see which sliding-attack path was
// compiled in.

#include <iostream>

#include "horizon/bitboard.h"
#include "horizon/version.h"

int main(int argc, char* argv[]) {
    horizon::bitboards::init();

    std::cout << horizon::engine_id() << "\n"
              << "sliding attacks: " << horizon::sliding_attack_backend() << "\n";

    if (argc > 1) {
        std::cerr << "unrecognised argument: " << argv[1] << "\n"
                  << "(the UCI loop, bench and perft arrive in M3)\n";
        return 1;
    }

    return 0;
}
