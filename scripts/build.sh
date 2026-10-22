#!/usr/bin/env bash
# Configure and build (inside the toolbox container on Silverblue).
#
# Usage:  scripts/build.sh [BUILD_TYPE] [extra cmake -D args...]
#   scripts/build.sh                    # Release
#   scripts/build.sh Debug
#   scripts/build.sh Sanitize
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"
BUILD_TYPE="${1:-Release}"; shift || true
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# A variant build -- same build type, different options -- needs its own
# directory, or it silently overwrites the binary something else is using.
# Naming the directory after the *variant* while keeping a real build type is
# what HORIZON_BUILD_DIR is for:
#
#   HORIZON_BUILD_DIR=tune scripts/build.sh Release -DHORIZON_TUNE=ON
#
# Passing the variant name as the build type instead gives an unoptimized
# binary, because CMake has no flags for a type it does not know.
BUILD_DIR="$ROOT/build/${HORIZON_BUILD_DIR:-$BUILD_TYPE}"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

# Silverblue has no compiler on the host, so everything runs in the toolbox
# there. Anywhere else (WSL, a plain Linux box) the tools are on PATH.
if command -v toolbox >/dev/null 2>&1; then
    run() { toolbox run -c "$CONTAINER" "$@"; }
else
    run() { "$@"; }
fi

run cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" "$@"
run cmake --build "$BUILD_DIR" --parallel

ln -sfn "$BUILD_DIR/compile_commands.json" "$ROOT/compile_commands.json" 2>/dev/null || true
