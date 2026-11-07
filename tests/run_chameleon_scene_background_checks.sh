#!/usr/bin/env bash
set -euo pipefail
ch_project=$(cd -- "$(dirname -- "$0")/.." && pwd)
ch_scene_build=$(mktemp -d "${TMPDIR:-/tmp}/chameleon-scene-checks.XXXXXX")
trap 'rm -rf "$ch_scene_build"' EXIT
cat > "$ch_scene_build/esp_heap_caps.h" <<'HEADER'
#pragma once
#include <cstddef>
constexpr int MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
void *ch_scene_test_allocate(size_t,int);
inline void *heap_caps_malloc(size_t bytes,int caps){return ch_scene_test_allocate(bytes,caps);}
HEADER
touch "$ch_scene_build/sdkconfig.h" "$ch_scene_build/esp_attr.h"
for ch_variant in valid invalid; do
  ch_bad=0
  if [[ "$ch_variant" == invalid ]]; then ch_bad=1; fi
  c++ -std=c++17 -O1 -Wall -Wextra -Werror -pedantic -DESP_PLATFORM \
    -fsanitize=undefined -fno-sanitize-recover=all -DLV_CONF_INCLUDE_SIMPLE \
    -DCH_TEST_BAD_SCENE="$ch_bad" -I"$ch_scene_build" -I"$ch_project/tests/chameleon_ui" \
    -I"$ch_project/managed_components/lvgl__lvgl" -I"$ch_project/main" \
    "$ch_project/main/chameleon_scene_background.cpp" "$ch_project/tests/chameleon_scene_background_test.cpp" \
    -o "$ch_scene_build/checks-$ch_variant"
  "$ch_scene_build/checks-$ch_variant"
done
