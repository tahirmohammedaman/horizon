#!/usr/bin/env bash
# Provision a Fedora WSL2 distro (or any plain Fedora) for Horizon.
#
# setup-toolbox.sh's sibling: the same packages, installed directly, because
# on WSL there is no immutable host to keep them off. On the G14 the engine,
# the tests, the harness and the backend run here; training runs on Windows
# itself, next to the data (D42).
#
#   wsl --install FedoraLinux-43     # gcc 15 / clang 21, as on the Yoga
#   wsl -d FedoraLinux-43 -- /mnt/c/Users/<you>/projects/horizon/scripts/setup-wsl.sh
set -euo pipefail

echo ">>> installing build dependencies"
sudo dnf install -y \
    gcc-c++ clang clang-tools-extra lld cmake ninja-build make git \
    libasan libubsan \
    python3-devel python3-pip \
    zstd libzstd-devel \
    libpq-devel \
    gdb valgrind perf

# The repo is LF-only (D40); a Windows-side checkout shares this working tree.
git config --global core.autocrlf input

echo
echo ">>> toolchain versions"
g++ --version | head -1
clang++ --version | head -1
clang-format --version
cmake --version | head -1
ninja --version

echo
echo ">>> CPU features the build and the NNUE dispatcher look for"
grep -o -w 'bmi2\|avx2\|avx512f\|avx512bw\|avx512_vnni' /proc/cpuinfo | sort -u | tr '\n' ' '
echo

cat <<'MSG'

Done. Build with:

    scripts/build.sh Release
    scripts/test.sh

MSG
