// SPDX-License-Identifier: MIT
#include "chameleon_scene_background.h"
#include "chameleon_scene_data.h"
#include "chameleon_assets.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace {
static_assert(static_cast<int>(CH_BACKGROUND_COUNT)==static_cast<int>(CH_SCENE_FIRST_INDEXED),"Keep the five legacy backgrounds unchanged");
constexpr unsigned kGridPixels=CH_SCENE_GRID_SIZE*CH_SCENE_GRID_SIZE;
constexpr size_t kPixelBytes=CH_SCENE_DISPLAY_SIZE*CH_SCENE_DISPLAY_SIZE*2u;
uint8_t *pixels=nullptr;
lv_image_dsc_t images[CH_SCENE_INDEXED_COUNT]{};
int loaded=-1;

bool valid(const ch_indexed_scene_t &scene){
    if(!scene.palette||!scene.indices||scene.reserved||!scene.palette_count||
       scene.palette_count>256||scene.index_bytes!=kGridPixels)return false;
    for(unsigned i=0;i<kGridPixels;++i)if(scene.indices[i]>=scene.palette_count)return false;
    return true;
}
uint8_t *allocate_pixels(){
#ifdef ESP_PLATFORM
    return static_cast<uint8_t *>(heap_caps_malloc(kPixelBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
    return static_cast<uint8_t *>(std::malloc(kPixelBytes));
#endif
}
}

const lv_image_dsc_t *ch_scene_background(unsigned index){
    if(index<CH_BACKGROUND_COUNT)return ch_backgrounds[index];
    if(index<CH_SCENE_FIRST_INDEXED||index>=CH_SCENE_FIRST_INDEXED+CH_SCENE_INDEXED_COUNT)return nullptr;
    const unsigned slot=index-CH_SCENE_FIRST_INDEXED;
    if(loaded==static_cast<int>(slot))return &images[slot];
    const auto &scene=ch_indexed_scenes[slot];
    if(!valid(scene))return nullptr;
    if(!pixels){pixels=allocate_pixels();if(!pixels)return nullptr;}

    // Neither a previously decoded LVGL entry nor an image object may reuse
    // stale data when the shared backing pixels change to another scene.
    if(loaded>=0)lv_image_cache_drop(&images[loaded]);
    lv_image_cache_drop(&images[slot]);
    for(unsigned y=0;y<CH_SCENE_DISPLAY_SIZE;++y){
        const unsigned sy=((2*y+1)*CH_SCENE_GRID_SIZE)/(2*CH_SCENE_DISPLAY_SIZE);
        const auto *row=scene.indices+sy*CH_SCENE_GRID_SIZE;
        auto *output=pixels+static_cast<size_t>(y)*CH_SCENE_DISPLAY_SIZE*2;
        for(unsigned x=0;x<CH_SCENE_DISPLAY_SIZE;++x){
            const unsigned sx=((2*x+1)*CH_SCENE_GRID_SIZE)/(2*CH_SCENE_DISPLAY_SIZE);
            const uint16_t color=scene.palette[row[sx]];
            output[2*x]=static_cast<uint8_t>(color);
            output[2*x+1]=static_cast<uint8_t>(color>>8);
        }
    }
    auto &image=images[slot];
    image={};image.header.magic=LV_IMAGE_HEADER_MAGIC;image.header.cf=LV_COLOR_FORMAT_RGB565;
    image.header.w=CH_SCENE_DISPLAY_SIZE;image.header.h=CH_SCENE_DISPLAY_SIZE;
    image.header.stride=CH_SCENE_DISPLAY_SIZE*2;
    image.data_size=kPixelBytes;image.data=pixels;
    loaded=static_cast<int>(slot);return &image;
}
