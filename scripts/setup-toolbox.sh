#!/usr/bin/env bash
# Create and provision the Horizon development container.
#
# Fedora Silverblue has no compiler on the host image, so all C++ work happens
# inside a toolbox. Run this once; afterwards use `toolbox enter horizon`
# or `toolbox run -c horizon <cmd>`.
set -euo pipefail

CONTAINER="${HORIZON_TOOLBOX:-horizon}"

# toolbox bind-mounts XDG_RUNTIME_DIR and fails with "host directory cannot be
# empty" when it is unset, which happens in non-interactive/non-login shells.
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

if ! toolbox list --containers | grep -qw "$CONTAINER"; then
    echo ">>> creating toolbox '$CONTAINER'"
    toolbox create --assumeyes "$CONTAINER"
else
    echo ">>> toolbox '$CONTAINER' already exists"
fi

echo ">>> installing build dependencies"
toolbox run -c "$CONTAINER" sudo dnf install -y \
    gcc-c++ clang lld cmake ninja-build make git \
    libasan libubsan \
    python3-devel python3-pip \
    zstd libzstd-devel \
    libpq-devel \
    gdb valgrind perf

echo
echo ">>> toolchain versions"
toolbox run -c "$CONTAINER" bash -lc 'g++ --version | head -1; clang++ --version | head -1; cmake --version | head -1; ninja --version'

cat <<'MSG'

Done. Build with:

    toolbox enter horizon
    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build

MSG
