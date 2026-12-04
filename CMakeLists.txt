cmake_minimum_required(VERSION 3.20)

project(horizon
    VERSION 0.1.0
    DESCRIPTION "Two chess engines sharing one search core"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(HORIZON_BUILD_TYPES Debug Release RelWithDebInfo Sanitize)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${HORIZON_BUILD_TYPES})
endif()

# An unrecognised build type is not a warning in CMake -- the flags variable
# for it is simply empty, and you get an unoptimized binary that looks
# entirely normal. A `tune` build made that way benched at 188 knps against
# Release's 2190, and the only symptom was that measurements took eleven
# times longer than they should have. Fail loudly instead.
if(CMAKE_BUILD_TYPE AND NOT CMAKE_BUILD_TYPE IN_LIST HORIZON_BUILD_TYPES)
    message(FATAL_ERROR
        "Unknown CMAKE_BUILD_TYPE '${CMAKE_BUILD_TYPE}'. "
        "Use one of: ${HORIZON_BUILD_TYPES}. "
        "To build a variant into its own directory, set HORIZON_BUILD_DIR "
        "instead -- for example: "
        "HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON")
endif()

option(HORIZON_TESTS  "Build the test suite"                        ON)
option(HORIZON_NATIVE "Tune for the build machine (-march=native)"  ON)
option(HORIZON_LTO    "Link-time optimization in Release builds"    ON)
option(HORIZON_TUNE   "Expose search parameters as UCI options"     OFF)
option(HORIZON_TEXEL  "Make the evaluation tables mutable, for Texel"  OFF)
option(HORIZON_SHOWCASE "Build the showcase-only tools (D52)"       OFF)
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
    engine/src/core/packed.cpp
    engine/src/eval/classic/classic.cpp
    engine/src/eval/classic/weights.cpp
    engine/src/eval/nnue/network.cpp
    engine/src/eval/nnue/nnue_eval.cpp
    engine/src/eval/nnue/simd.cpp
    engine/src/search/params.cpp
    engine/src/search/timeman.cpp
    engine/src/search/tt.cpp
    engine/src/search/movepick.cpp
    engine/src/search/search.cpp
    engine/src/tools/datagen.cpp
    engine/src/tools/texel.cpp
    engine/src/tools/pack.cpp
    engine/src/tools/epd.cpp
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
# horizon_tablebase -- showcase only (D52). It links against the engine to use
# its move generator; nothing in the engine, datagen or training links it.
# ---------------------------------------------------------------------------
if(HORIZON_SHOWCASE)
    add_executable(horizon_tablebase testing/tablebase/horizon_tablebase.cpp)
    target_link_libraries(horizon_tablebase PRIVATE horizon_core)
    horizon_apply_flags(horizon_tablebase)
endif()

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
message(STATUS "  tune / texel : ${HORIZON_TUNE} / ${HORIZON_TEXEL}")
message(STATUS "")
