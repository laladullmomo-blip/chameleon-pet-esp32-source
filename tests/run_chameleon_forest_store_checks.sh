#!/bin/sh
set -eu
ch_project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ch_build=$(mktemp -d "${TMPDIR:-/tmp}/chameleon-forest-store.XXXXXX")
trap 'rm -rf "$ch_build"' EXIT HUP INT TERM
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all \
 -I"$ch_project/tests/stubs" -I"$ch_project/main" \
 "$ch_project/main/chameleon_forest.cpp" "$ch_project/main/chameleon_forest_store.cpp" \
 "$ch_project/tests/chameleon_forest_store_test.cpp" -o "$ch_build/checks"
"$ch_build/checks"
