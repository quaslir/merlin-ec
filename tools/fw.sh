#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Build, flash and test merlin-ec firmware.
#
#   tools/fw.sh            build firmware
#   tools/fw.sh flash      build + flash
#   tools/fw.sh debug      build + gdb via OpenOCD
#   tools/fw.sh test       build + run host unit tests
#   tools/fw.sh clean      remove build dirs
#   BUILD_TYPE=Release tools/fw.sh flash

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
BUILD_DIR="$ROOT/build/firmware-${BUILD_TYPE,,}"
TEST_DIR="$ROOT/build/tests"
CMD="${1:-build}"

configure() {
    if [[ ! -f "$BUILD_DIR/build.ninja" ]]; then
        cmake -S "$ROOT/firmware" -B "$BUILD_DIR" -G Ninja \
              -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
    fi
}

configure_tests() {
    if [[ ! -f "$TEST_DIR/build.ninja" ]]; then
        cmake -S "$ROOT/firmware/tests" -B "$TEST_DIR" -G Ninja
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
    test)
        configure_tests
        cmake --build "$TEST_DIR"
        ctest --test-dir "$TEST_DIR" --output-on-failure
        ;;
    clean)
        rm -rf "$BUILD_DIR" "$TEST_DIR"
        echo "removed $BUILD_DIR $TEST_DIR"
        ;;
    *)
        echo "usage: $0 [build|flash|debug|test|clean]" >&2
        exit 1
        ;;
esac
