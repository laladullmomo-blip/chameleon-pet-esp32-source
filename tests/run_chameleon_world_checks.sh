#!/bin/sh
set -eu
ch_project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ch_world_build=$(mktemp -d "${TMPDIR:-/tmp}/chameleon-world-checks.XXXXXX")
trap 'rm -rf "$ch_world_build"' EXIT HUP INT TERM
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all \
 -I"$ch_project/main" "$ch_project/main/chameleon_world.cpp" \
 "$ch_project/tests/chameleon_world_test.cpp" -o "$ch_world_build/checks"
"$ch_world_build/checks"
