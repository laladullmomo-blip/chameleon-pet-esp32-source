// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include "lvgl.h"

// Small original code-native forest sprites. No pet body pixels are generated
// or stretched here. Descriptors are stable until clear(), which is only safe
// after LVGL users have been removed. A failed first PSRAM allocation can retry.
namespace ch_world_art {
enum class Sprite : uint8_t {
    Snail0, Snail1, Bird0, Bird1, Firefly0, Firefly1, Leaf0, Leaf1,
    Seed, Clue, Footprint,
    FlowerSeed, FlowerSprout, FlowerBud, FlowerBloom,
    MushroomSeed, MushroomSprout, MushroomBud, MushroomBloom,
    FernSeed, FernSprout, FernBud, FernBloom, Count
};
constexpr unsigned kSize = 16;
const lv_image_dsc_t *sprite(Sprite kind);
// kind: 0 flower, 1 mushroom, 2 fern. stage: 0 seed .. 3 mature.
const lv_image_dsc_t *plant(unsigned kind, unsigned stage);
void clear();
} // namespace ch_world_art
