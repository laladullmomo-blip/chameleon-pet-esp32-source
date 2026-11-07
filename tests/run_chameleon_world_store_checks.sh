#!/bin/sh
set -eu
ch_project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ch_store_build=$(mktemp -d "${TMPDIR:-/tmp}/chameleon-world-store.XXXXXX")
trap 'rm -rf "$ch_store_build"' EXIT HUP INT TERM
cat > "$ch_store_build/nvs.h" <<'HEADER'
#pragma once
#include "esp_err.h"
#include <cstddef>
#include <cstdint>
using nvs_handle_t=uint32_t;
constexpr int NVS_READWRITE=1;
esp_err_t nvs_open(const char *,int,nvs_handle_t *);
void nvs_close(nvs_handle_t);
esp_err_t nvs_get_blob(nvs_handle_t,const char *,void *,size_t *);
esp_err_t nvs_set_blob(nvs_handle_t,const char *,const void *,size_t);
esp_err_t nvs_commit(nvs_handle_t);
HEADER
c++ -std=c++17 -Wall -Wextra -Werror -pedantic \
 -fsanitize=undefined -fno-sanitize-recover=all \
 -I"$ch_store_build" -I"$ch_project/tests/stubs" -I"$ch_project/main" \
 "$ch_project/main/chameleon_state.cpp" "$ch_project/main/chameleon_world.cpp" \
 "$ch_project/main/chameleon_world_store.cpp" "$ch_project/tests/chameleon_world_store_test.cpp" \
 -o "$ch_store_build/checks"
"$ch_store_build/checks"
