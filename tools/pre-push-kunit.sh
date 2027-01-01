#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Run the driver's KUnit tests before a push. Called from .git/hooks/pre-push.
# Does nothing when the commits being pushed do not touch the driver.
# Tests the last commit, not uncommitted files. git push --no-verify skips it.
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
PATHS=(linux/driver tools/kunit.sh)

# What the remote already has: this branch there, or main for a new branch.
base="$(git rev-parse -q --verify '@{upstream}' || git rev-parse -q --verify origin/main || true)"
if [[ -n "$base" ]] && git diff --quiet "$base...HEAD" -- "${PATHS[@]}"; then
    exit 0
fi

echo "pre-push: running KUnit driver tests" >&2
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
git archive HEAD "${PATHS[@]}" | tar -x -C "$tmp"
# stdin carries the ref list for the other checks in the hook: leave it alone.
if ! "$tmp/tools/kunit.sh" </dev/null; then
    echo "pre-push: KUnit driver tests failed, push stopped" >&2
    exit 1
fi
