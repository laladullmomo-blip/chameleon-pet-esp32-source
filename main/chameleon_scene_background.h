// SPDX-License-Identifier: MIT
#pragma once
#include "lvgl.h"

// Use under the display lock. Legacy scenes 0..4 retain their original
// descriptors. New scenes share one full-resolution pixel cache: only the
// most recently requested indexed scene's descriptor may be displayed.
// A repeated request for that scene does no allocation, decoding or cache drop.
// Invalid indices, corrupt compiled data or unavailable PSRAM return nullptr.
const lv_image_dsc_t *ch_scene_background(unsigned index);
