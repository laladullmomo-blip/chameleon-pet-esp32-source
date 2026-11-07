// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { CH_SCENE_GRID_SIZE = 128, CH_SCENE_INDEXED_COUNT = 6,
       CH_SCENE_FIRST_INDEXED = 5, CH_SCENE_DISPLAY_SIZE = 466 };
typedef struct {
    const uint16_t *palette;
    const uint8_t *indices;
    uint32_t index_bytes;
    uint16_t palette_count;
    uint16_t reserved;
} ch_indexed_scene_t;

extern const ch_indexed_scene_t ch_indexed_scenes[CH_SCENE_INDEXED_COUNT];
#ifdef __cplusplus
}
#endif
