#include "chameleon_scene_background.h"
#include "chameleon_scene_data.h"
#include "chameleon_assets.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace {lv_image_dsc_t legacy[5]{};}
extern "C" {
const lv_image_dsc_t *const ch_backgrounds[5]={&legacy[0],&legacy[1],&legacy[2],&legacy[3],&legacy[4]};
void lv_image_cache_drop(const void *){}
}
int main(int argc,char **argv){
    assert(argc==CH_SCENE_INDEXED_COUNT+1);
    for(unsigned scene=0;scene<CH_SCENE_INDEXED_COUNT;++scene){
        std::ifstream stream(argv[scene+1],std::ios::binary);assert(stream);
        const std::vector<uint8_t> oracle((std::istreambuf_iterator<char>(stream)),{});
        const auto *image=ch_scene_background(CH_SCENE_FIRST_INDEXED+scene);assert(image);
        assert(oracle.size()==466u*466u*2u&&image->data_size==oracle.size());
        assert(!std::memcmp(image->data,oracle.data(),oracle.size())&&"every decoded scene pixel must match the independently rendered PNG oracle");
        assert(ch_scene_background(CH_SCENE_FIRST_INDEXED+scene)==image);
    }
    for(unsigned scene=0;scene<5;++scene)assert(ch_scene_background(scene)==&legacy[scene]);
    assert(!ch_scene_background(11));
    std::puts("all six real scene resources match every independently sampled RGB565 pixel");
}
