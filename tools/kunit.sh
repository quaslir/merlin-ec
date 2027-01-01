#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Run the driver's KUnit tests on this computer. The driver is built into a
# separate kernel that runs as an ordinary process (User Mode Linux), so the
# running system is not touched and root is not needed.
#
#   tools/kunit.sh                       build and run all tests
#   tools/kunit.sh 'merlin_ec.*driver*'  run the matching tests only
#   tools/kunit.sh --raw_output          show the whole kernel log
#   KERNEL=7.3.11 tools/kunit.sh         use another kernel version (>= 6.17)
#
# Arguments go to the kernel's kunit.py. The first run downloads the kernel
# source (about 250 MB) to ~/.cache/merlin-ec; CACHE_DIR=<dir> moves it.
set -euo pipefail

KERNEL="${KERNEL:-6.18.65}" # same version as on the Pi
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DRIVER="$ROOT/linux/driver"
CACHE="${CACHE_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/merlin-ec}"
SRC="$CACHE/linux-$KERNEL"
BUILD="$CACHE/kunit-$KERNEL"
URL="https://codeload.github.com/gregkh/linux/tar.gz/refs/tags/v$KERNEL"

missing=()
for tool in curl tar make gcc flex bison bc perl python3; do
    command -v "$tool" >/dev/null || missing+=("$tool")
done
if (( ${#missing[@]} > 0 )); then
    echo "error: not installed: ${missing[*]}" >&2
    exit 1
fi

if [[ ! -d "$SRC" ]]; then
    echo "Downloading Linux $KERNEL to $SRC" >&2
    mkdir -p "$CACHE"
    tmp="$(mktemp -d "$CACHE/download.XXXXXX")"
    trap 'rm -rf "$tmp"' EXIT
    curl -fL --retry 3 -o "$tmp/linux.tar.gz" "$URL"
    mkdir "$tmp/linux"
    tar -xzf "$tmp/linux.tar.gz" -C "$tmp/linux" --strip-components=1
    # Make the kernel build look into drivers/merlin_ec.
    echo 'obj-y += merlin_ec/' >>"$tmp/linux/drivers/Makefile"
    printf '\nsource "drivers/merlin_ec/Kconfig"\n' >>"$tmp/linux/Kconfig"
    mv "$tmp/linux" "$SRC"
    rm -rf "$tmp"
    trap - EXIT
fi

# Link the sources one by one: a link to the whole directory would also bring
# in .o files left by the module build, and make would take them as its own.
rm -rf "$SRC/drivers/merlin_ec"
mkdir "$SRC/drivers/merlin_ec"
ln -s "$DRIVER"/*.[ch] "$DRIVER"/{Kbuild,Kconfig,.kunitconfig} "$SRC/drivers/merlin_ec/"
# The module build leaves this generated file behind; it is not a source.
rm -f "$SRC/drivers/merlin_ec/"*.mod.c
# Always recompile the driver: make compares dates only and would keep objects
# from another checkout (git worktree) that shares this cache.
rm -rf "$BUILD/drivers/merlin_ec"

exec python3 "$SRC/tools/testing/kunit/kunit.py" run \
    --build_dir="$BUILD" --kunitconfig="$SRC/drivers/merlin_ec/.kunitconfig" "$@"
