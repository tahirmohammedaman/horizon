cmake_minimum_required(VERSION 3.20)

project(horizon
    VERSION 0.1.0
    DESCRIPTION "Two chess engines sharing one search core"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        Debug Release RelWithDebInfo Sanitize)
endif()

option(HORIZON_TESTS  "Build the test suite"                        ON)
option(HORIZON_NATIVE "Tune for the build machine (-march=native)"  ON)
option(HORIZON_LTO    "Link-time optimization in Release builds"    ON)
option(HORIZON_TUNE   "Expose search parameters as UCI options"     OFF)
set(HORIZON_PEXT "AUTO" CACHE STRING "Use BMI2 PEXT for sliding attacks (ON/OFF/AUTO)")

include(cmake/CompilerFlags.cmake)

# ---------------------------------------------------------------------------
# horizon_core — everything except main(), so tests can link against it
# ---------------------------------------------------------------------------
add_library(horizon_core STATIC
    engine/src/core/bitboard.cpp
    engine/src/core/attacks.cpp
    engine/src/core/zobrist.cpp
    engine/src/core/position.cpp
    engine/src/core/movegen.cpp
    engine/src/core/notation.cpp
    engine/src/core/perft.cpp
    engine/src/eval/classic/classic.cpp
    engine/src/search/params.cpp
    engine/src/search/timeman.cpp
    engine/src/search/tt.cpp
    engine/src/search/movepick.cpp
    engine/src/search/search.cpp
    engine/src/uci/uci.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(horizon_core PUBLIC Threads::Threads)

target_include_directories(horizon_core PUBLIC engine/include)
horizon_apply_flags(horizon_core)

# ---------------------------------------------------------------------------
# horizon — the UCI executable
# ---------------------------------------------------------------------------
add_executable(horizon engine/src/main.cpp)
target_link_libraries(horizon PRIVATE horizon_core)
horizon_apply_flags(horizon)

# ---------------------------------------------------------------------------
# tests
# ---------------------------------------------------------------------------
if(HORIZON_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
message(STATUS "")
message(STATUS "Horizon ${PROJECT_VERSION}")
message(STATUS "  build type   : ${CMAKE_BUILD_TYPE}")
message(STATUS "  compiler     : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  native tune  : ${HORIZON_NATIVE}")
message(STATUS "  PEXT sliders : ${HORIZON_PEXT_ENABLED} (requested: ${HORIZON_PEXT})")
message(STATUS "  LTO          : ${HORIZON_LTO_ENABLED}")
message(STATUS "  tests        : ${HORIZON_TESTS}")
message(STATUS "")
