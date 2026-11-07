#!/usr/bin/env bash
set -euo pipefail
ch_project=$(cd -- "$(dirname -- "$0")/.." && pwd)
ch_art_build=$(mktemp -d "${TMPDIR:-/tmp}/chameleon-world-art-checks.XXXXXX")
trap 'rm -rf "$ch_art_build"' EXIT
if [[ ! -d "$ch_project/managed_components/lvgl__lvgl" ]]; then
  echo '请先准备项目已固定版本的官方 LVGL 依赖，再运行森林小物检查。' >&2
  exit 1
fi
cat > "$ch_art_build/esp_heap_caps.h" <<'HEADER'
#pragma once
#include <cstddef>
constexpr int MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
void *ch_world_art_test_allocate(size_t,int);
void ch_world_art_test_free(void *);
inline void *heap_caps_malloc(size_t bytes,int caps){return ch_world_art_test_allocate(bytes,caps);}
inline void heap_caps_free(void *memory){ch_world_art_test_free(memory);}
HEADER
c++ -std=c++17 -O1 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all \
  -DESP_PLATFORM -DLV_KCONFIG_IGNORE -DLV_CONF_INCLUDE_SIMPLE -I"$ch_art_build" \
  -I"$ch_project/tests/chameleon_ui" -I"$ch_project/managed_components/lvgl__lvgl" -I"$ch_project/main" \
  "$ch_project/main/chameleon_world_art.cpp" "$ch_project/tests/chameleon_world_art_test.cpp" \
  -o "$ch_art_build/world_art_checks"
"$ch_art_build/world_art_checks"
