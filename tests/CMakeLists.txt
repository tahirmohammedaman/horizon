include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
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
)

target_link_libraries(horizon_tests PRIVATE horizon_core doctest::doctest)
horizon_apply_flags(horizon_tests)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(horizon_tests)
