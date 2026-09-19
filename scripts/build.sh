#!/usr/bin/env bash
# Configure and build inside the toolbox container.
#
# Usage:  scripts/build.sh [BUILD_TYPE] [extra cmake -D args...]
#   scripts/build.sh                    # Release
#   scripts/build.sh Debug
#   scripts/build.sh Sanitize
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"
BUILD_TYPE="${1:-Release}"; shift || true
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/build/$BUILD_TYPE"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

run() { toolbox run -c "$CONTAINER" "$@"; }

run cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" "$@"
run cmake --build "$BUILD_DIR" --parallel

ln -sfn "$BUILD_DIR/compile_commands.json" "$ROOT/compile_commands.json" 2>/dev/null || true
