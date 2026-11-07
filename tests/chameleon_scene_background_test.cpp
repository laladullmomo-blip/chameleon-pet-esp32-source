#include "chameleon_scene_background.h"
#include "chameleon_scene_data.h"
#include "chameleon_assets.h"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <vector>

namespace {
uint8_t grids[6][128*128]{};
const uint16_t palette[]={0xf800,0x07e0,0x001f};
lv_image_dsc_t legacy[5]{};
bool fail_allocation=true;
unsigned allocations=0;
std::vector<const void *> dropped;
uint16_t pixel(const lv_image_dsc_t *image,unsigned x,unsigned y){
    const auto *p=image->data+y*image->header.stride+x*2;
    return p[0]|static_cast<uint16_t>(p[1])<<8;
}
}
extern "C" {
const lv_image_dsc_t *const ch_backgrounds[5]={&legacy[0],&legacy[1],&legacy[2],&legacy[3],&legacy[4]};
const ch_indexed_scene_t ch_indexed_scenes[6]={
    {palette,grids[0],128*128,3,0},{palette,grids[1],128*128,3,0},
    {palette,grids[2],128*128,3,0},{palette,grids[3],128*128,3,0},
    {palette,grids[4],128*128,3,0},
#if CH_TEST_BAD_SCENE
    {palette,grids[5],128*128-1,3,0}
#else
    {palette,grids[5],128*128,3,0}
#endif
};
void lv_image_cache_drop(const void *source){dropped.push_back(source);}
}
void *ch_scene_test_allocate(size_t size,int caps){
    assert(size==466u*466u*2u&&caps==3);++allocations;
    return fail_allocation?nullptr:std::malloc(size);
}

int main(){
    for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){
        grids[0][y*128+x]=x>=64?1:y>=64?2:0;
        grids[1][y*128+x]=(x+y)%3;
        for(unsigned slot=2;slot<6;++slot)grids[slot][y*128+x]=(slot+x/16+y/16)%3;
    }
    for(unsigned i=0;i<5;++i)assert(ch_scene_background(i)==&legacy[i]);
    assert(!ch_scene_background(11)&&!ch_scene_background(999999));
    assert(allocations==0&&dropped.empty());
    assert(!ch_scene_background(5)&&allocations==1&&dropped.empty());
    fail_allocation=false;
    const auto *first=ch_scene_background(5);assert(first&&allocations==2);
    assert(first->header.magic==LV_IMAGE_HEADER_MAGIC&&first->header.cf==LV_COLOR_FORMAT_RGB565);
    assert(first->header.w==466&&first->header.h==466&&first->header.stride==932&&first->data_size==434312);
    // Analytic quadrant boundaries are exactly at the 233px half-screen;
    // checking every pixel catches off-by-one rows and palette endianness.
    for(unsigned y=0;y<466;++y)for(unsigned x=0;x<466;++x)
        assert(pixel(first,x,y)==(x>=233?0x07e0:y>=233?0x001f:0xf800));
    const auto drops=dropped.size();for(int i=0;i<500;++i)assert(ch_scene_background(5)==first);
    assert(allocations==2&&dropped.size()==drops);
    const auto *second=ch_scene_background(6);assert(second&&second!=first&&second->data==first->data&&allocations==2);
    assert(dropped.size()==drops+2&&dropped[drops]==first&&dropped.back()==second);
    // The first source cells occupy 4,3,4,4 destination pixels under
    // nearest-centre sampling. These independent edge examples match Pillow.
    const unsigned sample_cells[]={0,0,0,0,1,1,1,2,2,2,2,3,3,3,3,4};
    for(unsigned x=0;x<16;++x)assert(pixel(second,x,0)==palette[sample_cells[x]%3]);
    assert(pixel(second,465,465)==palette[(127+127)%3]);
    const std::vector<uint8_t> before(second->data,second->data+second->data_size);
    const auto before_drops=dropped.size();grids[2][15]=255;
    assert(!ch_scene_background(7)&&dropped.size()==before_drops&&allocations==2);
    assert(!std::memcmp(before.data(),second->data,before.size()));grids[2][15]=2;
    assert(ch_scene_background(7));
    for(unsigned index=8;index<10;++index)assert(ch_scene_background(index));
#if CH_TEST_BAD_SCENE
    const auto count=dropped.size();assert(!ch_scene_background(10)&&dropped.size()==count);
#else
    assert(ch_scene_background(10));
#endif
    for(unsigned i=0;i<5;++i)assert(ch_scene_background(i)==&legacy[i]);
    assert(allocations==2);
    assert(ch_scene_background(5)==first&&pixel(first,0,0)==0xf800);
    std::puts("scene background cache checks passed: legacy, allocation failure, palette, full-scale edges, cache reuse and invalid data");
}
