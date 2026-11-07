// SPDX-License-Identifier: MIT
#pragma once

#include "chameleon_state.h"
#include "lvgl.h"

// LVGL-thread-only runtime tinting. Approved flash assets remain read-only.
namespace ch_mood {
enum class Tone { Original, Happy, Unhappy, Hungry, Sick, CamouflageMoss, CamouflageBark, CamouflageMoon };

// Sleeping always retains the approved original colors, including sick sleep.
Tone choose(const ch::State &state);

// At most two tinted or mirrored frames live in reusable PSRAM buffers. A returned
// descriptor remains valid until its slot is reused by a later frame() call.
// Set it as the LVGL image source when the source, stage, or tone changes.
// stage is CH_STAGE_*; omission identifies approved sources automatically.
// Original without a pattern/mirror, unsupported formats, and allocation
// failures return source intact.
// pattern: 0 original, 1 moss spots, 2 moonlit bands, 3 golden flecks.
// Patterns are restricted to the adult's approved green body pixels. Negative
// mood colors, camouflage, sick art and sleep art suppress them.
const lv_image_dsc_t *frame(const lv_image_dsc_t *source, Tone tone, int stage = -1, bool mirror_x = false, uint8_t pattern = 0);

// Recover the approved asset behind one of this module's live descriptors.
const void *source_for(const void *source);

// Call only after LVGL images using tinted descriptors have been removed.
void clear();
} // namespace ch_mood
