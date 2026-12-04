include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(doctest)

add_executable(horizon_tests
    test_main.cpp
    bitboard_test.cpp
    attacks_test.cpp
    zobrist_test.cpp
    position_test.cpp
    movegen_test.cpp
    perft_test.cpp
    search_test.cpp
    see_test.cpp
    eval_test.cpp
    tt_test.cpp
    movepick_test.cpp
    weights_test.cpp
    nnue_test.cpp
    nnue_parity_test.cpp
    datagen_test.cpp
    epd_test.cpp
)

target_link_libraries(horizon_tests PRIVATE horizon_core doctest::doctest)

# The evaluation's own headers -- piece-square tables, term curves -- are not
# part of the public interface, but they are exactly the thing worth asserting
# on directly: a table is testable in a way that a blended position score is
# not, because moving one piece to test it changes what every other piece can
# reach.
target_include_directories(horizon_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/eval/classic)

# The shell subcommands (datagen, pack) are tested through their entry points.
target_include_directories(horizon_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/tools)
horizon_apply_flags(horizon_tests)

# Where nnue_parity_test finds its fixture (train/dump_parity.py writes it).
# Nets are gitignored, so this is a path on the machine, not in the repo.
set(HORIZON_PARITY_DIR "${CMAKE_SOURCE_DIR}/data/parity" CACHE PATH
    "Directory holding net.hnn and positions.txt for nnue_parity_test")
target_compile_definitions(horizon_tests PRIVATE HORIZON_PARITY_DIR="${HORIZON_PARITY_DIR}")

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(horizon_tests)
