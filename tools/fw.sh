#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Build and flash merlin-ec firmware.
#
#   tools/fw.sh            build
#   tools/fw.sh flash      build + flash
#   tools/fw.sh debug      build + gdb via OpenOCD
#   tools/fw.sh clean      remove build dir
#   BUILD_TYPE=Release tools/fw.sh flash

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
BUILD_DIR="$ROOT/build/firmware-${BUILD_TYPE,,}"
CMD="${1:-build}"

configure() {
    if [[ ! -f "$BUILD_DIR/build.ninja" ]]; then
        cmake -S "$ROOT/firmware" -B "$BUILD_DIR" -G Ninja \
              -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
    fi
}

case "$CMD" in
    build)
        configure
        cmake --build "$BUILD_DIR"
        ;;
    flash|debug)
        configure
        cmake --build "$BUILD_DIR" --target "$CMD"
        ;;
    clean)
        rm -rf "$BUILD_DIR"
        echo "removed $BUILD_DIR"
        ;;
    *)
        echo "usage: $0 [build|flash|debug|clean]" >&2
        exit 1
        ;;
esac
