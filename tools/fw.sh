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
#   tools/fw.sh format [FILE...]        clang-format firmware sources in place
#   tools/fw.sh format-check [FILE...]  list unformatted files, exit 1 if any
#   BUILD_TYPE=Release tools/fw.sh flash
#   CLANG_FORMAT=clang-format-19 tools/fw.sh format
#
# format/format-check default to every tracked .c/.h under firmware/; the
# style is the repository's .clang-format (linux/ keeps its own and is not
# touched here).
#  SPI_SELFTEST=OFF tools/fw.sh flash   build without the SPI3 loopback selftest (for the Pi)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
BUILD_DIR="$ROOT/build/firmware-${BUILD_TYPE,,}"
TEST_DIR="$ROOT/build/tests"
CMD="${1:-build}"
CLANG_FORMAT="${CLANG_FORMAT:-clang-format}"

configure() {
    cmake -S "$ROOT/firmware" -B "$BUILD_DIR" -G Ninja \
          -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
          -DSPI_SELFTEST="${SPI_SELFTEST:-ON}"
}
configure_tests() {
    if [[ ! -f "$TEST_DIR/build.ninja" ]]; then
        cmake -S "$ROOT/firmware/tests" -B "$TEST_DIR" -G Ninja
    fi
}

# Files to format: the arguments given, else tracked firmware C sources.
format_files() {
    if (( $# > 0 )); then
        printf '%s\n' "$@"
    else
        git -C "$ROOT" ls-files -- 'firmware/*.c' 'firmware/*.h' |
            sed "s|^|$ROOT/|"
    fi
}

need_clang_format() {
    if ! command -v "$CLANG_FORMAT" >/dev/null; then
        echo "error: $CLANG_FORMAT not found (set CLANG_FORMAT=...)" >&2
        exit 1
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
    format)
        need_clang_format
        shift
        format_files "$@" | xargs -r -d '\n' "$CLANG_FORMAT" -i --style=file
        echo "formatted with $("$CLANG_FORMAT" --version)"
        ;;
    format-check)
        need_clang_format
        shift
        bad=()
        while IFS= read -r f; do
            if ! "$CLANG_FORMAT" --dry-run --Werror --style=file "$f" 2>/dev/null; then
                bad+=("${f#"$ROOT"/}")
            fi
        done < <(format_files "$@")
        if (( ${#bad[@]} > 0 )); then
            printf 'needs formatting: %s\n' "${bad[@]}" >&2
            echo "run: tools/fw.sh format" >&2
            exit 1
        fi
        echo "all files formatted"
        ;;
    clean)
        rm -rf "$BUILD_DIR" "$TEST_DIR"
        echo "removed $BUILD_DIR $TEST_DIR"
        ;;
    *)
        echo "usage: $0 [build|flash|debug|test|clean|format|format-check]" >&2
        exit 1
        ;;
esac
