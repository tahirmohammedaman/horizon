#!/usr/bin/env bash
# Regenerate engine/include/horizon/magic_numbers.h.
#
# Only needed after changing the PRNG seed or the relevant-occupancy mask
# construction in attacks.cpp. Build must be non-PEXT, since the PEXT path
# never computes magics.
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$ROOT/engine/include/horizon/magic_numbers.h"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

# Silverblue has no compiler on the host, so everything runs in the toolbox
# there. Anywhere else (WSL, a plain Linux box) the tools are on PATH.
if command -v toolbox >/dev/null 2>&1; then
    run() { toolbox run -c "$CONTAINER" "$@"; }
else
    run() { "$@"; }
fi

# Build a magic-path core with the current constants neutralised, so the
# search runs and reports what it actually finds.
run cmake -S "$ROOT" -B "$TMP/b" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DHORIZON_PEXT=OFF -DHORIZON_TESTS=OFF >/dev/null
run cmake --build "$TMP/b" --target horizon_core >/dev/null
run g++ -std=c++20 -O2 -I"$ROOT/engine/include" \
    "$ROOT/tools/gen_magics.cpp" "$TMP/b/libhorizon_core.a" -o "$TMP/gen"

{
    sed -n '1,/^namespace horizon {$/p' "$OUT"
    echo
    run "$TMP/gen"
    echo '}  // namespace horizon'
    echo
    echo '#endif  // HORIZON_MAGIC_NUMBERS_H'
} > "$TMP/new.h"

mv "$TMP/new.h" "$OUT"
echo "regenerated $OUT"
