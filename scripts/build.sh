#!/bin/sh
# Build the plugin bundle. arm64 macOS.
#
#   scripts/build.sh [extra cmake -D flags...]
#
# Everything the build needs beyond a compiler is found or fetched by CMake:
# the libobs headers matching the installed OBS, simde, and the engine's
# Rust staticlib from the sibling checkout. Output:
#   build/cmake/lunalux-obs.plugin
set -eu

cd "$(dirname "$0")/.."

if [ "$(uname -m)" != "arm64" ]; then
    echo "error: LunaLux OBS builds for arm64 macOS only (see README.md)" >&2
    exit 1
fi

for tool in cmake cargo; do
    command -v "$tool" >/dev/null 2>&1 || {
        echo "error: $tool is not on PATH" >&2
        echo "       cmake: brew install cmake" >&2
        echo "       cargo: https://rustup.rs" >&2
        exit 1
    }
done

cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure

echo
echo "built: build/cmake/lunalux-obs.plugin"
echo "install it for this user: scripts/dev-install.sh"
