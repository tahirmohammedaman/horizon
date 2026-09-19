#!/usr/bin/env bash
# Build and run the test suite inside the toolbox.
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"
BUILD_TYPE="${1:-Release}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

"$ROOT/scripts/build.sh" "$BUILD_TYPE"
toolbox run -c "$CONTAINER" ctest --test-dir "$ROOT/build/$BUILD_TYPE" --output-on-failure
