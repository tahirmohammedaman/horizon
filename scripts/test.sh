#!/usr/bin/env bash
# Build and run the test suite (inside the toolbox on Silverblue).
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"
BUILD_TYPE="${1:-Release}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

# Silverblue has no compiler on the host, so everything runs in the toolbox
# there. Anywhere else (WSL, a plain Linux box) the tools are on PATH.
if command -v toolbox >/dev/null 2>&1; then
    run() { toolbox run -c "$CONTAINER" "$@"; }
else
    run() { "$@"; }
fi

"$ROOT/scripts/build.sh" "$BUILD_TYPE"
run ctest --test-dir "$ROOT/build/$BUILD_TYPE" --output-on-failure
