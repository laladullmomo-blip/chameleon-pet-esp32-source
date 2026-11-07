// SPDX-License-Identifier: MIT
#include "chameleon_world_art.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace {
std::map<void *,size_t> allocations;
size_t calls=0,live=0,peak=0,drops=0;
bool fail=false;
}
void *ch_world_art_test_allocate(size_t bytes,int caps) {
    assert(caps==3);
    if(fail)return nullptr;
    void *memory=std::malloc(bytes);assert(memory);
    allocations[memory]=bytes;++calls;live+=bytes;peak=std::max(peak,live);return memory;
}
void ch_world_art_test_free(void *memory) {
    assert(allocations.count(memory));live-=allocations[memory];allocations.erase(memory);std::free(memory);
}
extern "C" void lv_image_cache_drop(const void *image){assert(image);++drops;}

int main() {
    using ch_world_art::Sprite;
    constexpr auto count=static_cast<unsigned>(Sprite::Count);
    static_assert(count==23,"Keep all nine feature sprite roles represented");
    assert(ch_world_art::sprite(Sprite::Count)==nullptr&&ch_world_art::sprite(static_cast<Sprite>(255))==nullptr);
    assert(calls==0&&live==0);
    fail=true;assert(ch_world_art::sprite(Sprite::Snail0)==nullptr&&calls==0);
    fail=false;
    std::vector<const lv_image_dsc_t *> images;
    for(unsigned i=0;i<count;++i) {
        const auto *image=ch_world_art::sprite(static_cast<Sprite>(i));assert(image);
        assert(image->header.magic==LV_IMAGE_HEADER_MAGIC&&image->header.cf==LV_COLOR_FORMAT_RGB565A8);
        assert(image->header.w==16&&image->header.h==16&&image->header.stride==32&&image->data_size==768);
        const auto *alpha=image->data+512;unsigned opaque=0;
        for(unsigned pixel=0;pixel<256;++pixel) {
            assert(alpha[pixel]==0||alpha[pixel]==255);opaque+=alpha[pixel]!=0;
            if(!alpha[pixel])assert(!image->data[pixel*2]&&!image->data[pixel*2+1]);
        }
        assert(opaque>=8&&opaque<200&&"small objects must have recognizable bodies and transparent surroundings");
        assert(!alpha[0]&&!alpha[15]&&!alpha[240]&&!alpha[255]);
        assert(ch_world_art::sprite(static_cast<Sprite>(i))==image);
        for(const auto *other:images)assert(other!=image&&other->data!=image->data);
        images.push_back(image);
    }
    assert(calls==1&&live==count*768&&peak==17664&&drops==0);
    for(unsigned i=0;i<6;i+=2)assert(std::memcmp(images[i]->data,images[i+1]->data,768)!=0&&"neighbors need genuinely different pixel poses");
    assert(std::memcmp(images[6]->data,images[7]->data,768)!=0);
    for(unsigned kind=0;kind<3;++kind)for(unsigned stage=0;stage<4;++stage) {
        const auto *image=ch_world_art::plant(kind,stage);
        assert(image==images[static_cast<unsigned>(Sprite::FlowerSeed)+kind*4+stage]);
        if(stage)assert(std::memcmp(image->data,ch_world_art::plant(kind,stage-1)->data,768)!=0);
    }
    assert(ch_world_art::plant(3,0)==nullptr&&ch_world_art::plant(0,4)==nullptr);
    ch_world_art::clear();assert(live==0&&allocations.empty()&&drops==count);
    fail=true;assert(ch_world_art::plant(1,3)==nullptr);fail=false;
    assert(ch_world_art::plant(1,3));assert(calls==2);
    ch_world_art::clear();assert(!live&&allocations.empty()&&drops==count+1);
    ch_world_art::clear();assert(drops==count+1);
    std::puts("World art checks passed: 23 distinct stable 16px sprite roles, transparent binary alpha, genuine neighbor poses, plant stages, PSRAM reuse and allocation recovery; peak 17,664 bytes.");
}
