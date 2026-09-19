#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "horizon/bitboard.h"

int main(int argc, char** argv) {
    // Every table in the engine is built here; nothing below works without it.
    horizon::bitboards::init();

    doctest::Context context;
    context.applyCommandLine(argc, argv);
    return context.run();
}
