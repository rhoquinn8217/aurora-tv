#!/bin/sh
# This fork's own tests of the TV app: the parts of it that are plain C and can be
# tried by themselves. No hardware, no television, no stream, no webOS toolchain.
#
# Run from the repo root:  ./tests/ctmbridge/run-tests.sh
#
# Ordinary cc, as the bridge core's own tests (third_party/ctm-bridge-webos,
# tests/run-tests.sh): anything that needed more would not get run. GuiDev1994's
# tests (tests/app, tests/core) are CMake's and link the whole app; these do not.
set -e

cd "$(dirname "$0")/../.."
fail=0

for src in tests/ctmbridge/test_*.c; do
    name=$(basename "$src" .c)
    printf '\n=== %s ===\n' "$name"
    cc -std=c11 -Wall -Wextra -Werror -o "/tmp/aurora-$name" "$src" || { fail=1; continue; }
    "/tmp/aurora-$name" || fail=1
done

if [ "$fail" -ne 0 ]; then
    printf '\nSOMETHING FAILED\n\n'
    exit 1
fi
printf '\nall tests passed\n\n'
