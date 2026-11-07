#include "chameleon_world.h"
#include <algorithm>
#include <limits>

namespace ch_world {
namespace {
constexpr uint16_t kSceneMask=(1u<<ch::kSceneCount)-1;
constexpr uint32_t kClueWaitMs=120000,kAmbientWaitMs=120000,kCheckpointMs=300000;
constexpr uint32_t kMaxTickMs=6u*60u*60u*1000u;
constexpr ch::Scene kDays[kBiomeCount]={ch::Scene::Forest,ch::Scene::Clearing,ch::Scene::Meadow,ch::Scene::FlowerMeadow,ch::Scene::Mosswood,ch::Scene::Canopy};
constexpr ch::Scene kNights[kBiomeCount]={ch::Scene::Night,ch::Scene::Clearing,ch::Scene::MeadowNight,ch::Scene::FlowerNight,ch::Scene::MosswoodNight,ch::Scene::CanopyNight};
constexpr uint8_t kRoutes[kBiomeCount]={0b110010,0b001101,0b001010,0b010110,0b101001,0b010001};
bool scene_valid(ch::Scene scene){return static_cast<unsigned>(scene)<ch::kSceneCount;}
bool stage_valid(ch::GrowthStage stage){return static_cast<unsigned>(stage)<=static_cast<unsigned>(ch::GrowthStage::Adult);}
bool scene_night(ch::Scene scene){return scene==ch::Scene::Night||scene==ch::Scene::MeadowNight||scene==ch::Scene::FlowerNight||scene==ch::Scene::MosswoodNight||scene==ch::Scene::CanopyNight;}
bool night(const Context &context){return context.hour>=0&&context.hour<24?(context.hour>=20||context.hour<6):scene_night(context.scene);}
uint16_t added(uint16_t value,unsigned amount=1){return static_cast<uint16_t>(std::min(65535u,static_cast<unsigned>(value)+amount));}
uint32_t reduced(uint32_t value,uint32_t elapsed){return elapsed>=value?0:value-elapsed;}
bool visited_biome(uint16_t mask,int group){return group>=0&&group<kBiomeCount&&(mask&((1u<<static_cast<unsigned>(kDays[group]))|(1u<<static_cast<unsigned>(kNights[group]))));}
bool allowed(const Context &context){return context.eligible&&!context.sleeping&&scene_valid(context.scene)&&stage_valid(context.stage);}
}

int biome(ch::Scene scene){
    for(int i=0;i<kBiomeCount;++i)if(scene==kDays[i]||scene==kNights[i])return i;
    return -1;
}
ch::Scene biome_scene(int index,bool dark){return index>=0&&index<kBiomeCount?(dark?kNights[index]:kDays[index]):ch::Scene::Forest;}
const char *biome_name(int index){constexpr const char *names[]={"蘑菇森林","林间草地","蘑菇草地","林间花地","苔藓蘑菇林","高处树冠"};return index>=0&&index<kBiomeCount?names[index]:"未知森林";}
const char *personality_name(Personality value){constexpr const char *names[]={"好奇","慢悠悠","黏人"};return static_cast<unsigned>(value)<3?names[static_cast<unsigned>(value)]:"好奇";}
const char *plant_name(Plant value){constexpr const char *names[]={"空地","小花","蘑菇","蕨叶"};return static_cast<unsigned>(value)<4?names[static_cast<unsigned>(value)]:"空地";}
const char *neighbor_name(Neighbor value){constexpr const char *names[]={"慢慢蜗牛","枝头小鸟","萤火虫"};return static_cast<unsigned>(value)<3?names[static_cast<unsigned>(value)]:"森林邻居";}
const char *skin_name(Skin value){constexpr const char *names[]={"原来的花纹","苔藓斑点","月光青纹","花地金纹"};return static_cast<unsigned>(value)<4?names[static_cast<unsigned>(value)]:names[0];}
bool mature(const Plot &plot){return plot.kind>=1&&plot.kind<=3&&plot.growth_ms>=kPlantMatureMs&&plot.water>=2&&plot.sun>=1;}
int plant_stage(const Plot &plot){
    if(plot.kind==0||plot.kind>3)return -1;
    if(mature(plot))return 3;
    return plot.growth_ms>=kPlantMatureMs/2?2:plot.growth_ms>=kPlantMatureMs/6?1:0;
}
bool valid_state(const State &saved){
    if(saved.meals>kPetReceiptLimit||saved.strokes>kPetReceiptLimit||saved.powered_ms>ch::kMaxCompanionMs||saved.visited_mask&~kSceneMask||saved.seeds>99||
       saved.clue_wait_ms>kClueWaitMs||saved.gift_wait_ms>kGiftWaitMs||saved.ambient_wait_ms>kAmbientWaitMs||
       (saved.skin_unlocked&0xf0)||!(saved.skin_unlocked&1)||saved.skin>3||!(saved.skin_unlocked&(1u<<saved.skin))||
       saved.last_food>3||saved.last_game>3||saved.dream>2||saved.last_neighbor>2||saved.ambient_cursor>7||saved.reserved)return false;
    for(const auto byte:saved.reserved_tail)if(byte)return false;
    for(const auto &plot:saved.plots){
        if(plot.kind>3||plot.water>2||plot.sun>1||plot.reserved||plot.growth_ms>kPlantMatureMs||
           plot.water_wait_ms>kGardenActionWaitMs||plot.sun_wait_ms>kGardenActionWaitMs)return false;
        if(!plot.kind&&(plot.growth_ms||plot.water_wait_ms||plot.sun_wait_ms||plot.water||plot.sun))return false;
    }
    return true;
}

Model::Model(){initialize();}
void Model::initialize(uint32_t meals,uint32_t strokes,uint32_t games){
    state=State{};state.meals=std::min(meals,kPetReceiptLimit);state.strokes=std::min(strokes,kPetReceiptLimit);state.games=games;
    event_=Event{};dirty_=false;clock_ready_=false;clock_=0;checkpoint_ms_=0;
}
bool Model::restore(const State &saved){
    if(!valid_state(saved))return false;
    state=saved;event_=Event{};dirty_=false;clock_ready_=false;clock_=0;checkpoint_ms_=0;
    return true;
}
void Model::cancel_event(){event_=Event{};state.ambient_wait_ms=std::max<uint32_t>(state.ambient_wait_ms,12000u);}
bool Model::event_live(Activity activity,uint64_t now) const{
    return event_.kind==activity&&!event_.claimed&&(!clock_ready_||now>=clock_)&&now>=event_.start&&now-event_.start<event_.duration;
}
void Model::begin(Activity activity,uint64_t now,uint32_t duration){
    event_=Event{};event_.kind=activity;event_.start=now;event_.duration=duration;
    state.ambient_wait_ms=kAmbientWaitMs;dirty_=true;
}
unsigned Model::explored_biomes() const{unsigned count=0;for(int i=0;i<kBiomeCount;++i)if(visited_biome(state.visited_mask,i))++count;return count;}
void Model::unlock(){
    const auto before=state.skin_unlocked;
    if(explored_biomes()>=3)state.skin_unlocked|=1u<<static_cast<unsigned>(Skin::Moss);
    unsigned dark=0;for(int i=0;i<ch::kSceneCount;++i)if(scene_night(static_cast<ch::Scene>(i))&&(state.visited_mask&(1u<<i)))++dark;
    if(dark>=3)state.skin_unlocked|=1u<<static_cast<unsigned>(Skin::Moon);
    if(visited_biome(state.visited_mask,3))for(const auto &plot:state.plots)if(mature(plot))state.skin_unlocked|=1u<<static_cast<unsigned>(Skin::Gold);
    if(before!=state.skin_unlocked)dirty_=true;
}
bool Model::visit(ch::Scene scene){
    const int group=biome(scene);if(group<0)return false;
    const auto flag=static_cast<uint16_t>(1u<<static_cast<unsigned>(scene));if(state.visited_mask&flag)return false;
    const bool first=!state.visited_mask,already=visited_biome(state.visited_mask,group);
    state.visited_mask|=flag;
    if(!already){state.traits[0]=added(state.traits[0],2);if(!first)state.seeds=std::min<uint16_t>(99,state.seeds+1);}
    unlock();dirty_=true;return true;
}
bool Model::can_travel(ch::Scene from,ch::Scene to) const{
    const int a=biome(from),b=biome(to);return a>=0&&b>=0&&a!=b&&(visited_biome(state.visited_mask,b)||(kRoutes[a]&(1u<<b)));
}
bool Model::start_travel(ch::Scene from,ch::Scene to,uint64_t now){
    if(active()||!can_travel(from,to)||(clock_ready_&&now<clock_))return false;
    begin(Activity::Travel,now,2600);event_.target_scene=to;return true;
}
bool Model::start_hide(uint64_t now,const Context &context){
    if(active()||!allowed(context)||(clock_ready_&&now<clock_))return false;
    begin(Activity::Hide,now,15000);event_.target_scene=context.scene;return true;
}
bool Model::find_hide(uint64_t now){
    if(!event_live(Activity::Hide,now))return false;
    state.found_hide=added(state.found_hide);state.traits[0]=added(state.traits[0]);
    cancel_event();dirty_=true;return true;
}
bool Model::claim_clue(uint64_t now){
    if(!event_live(Activity::Clue,now)||state.clue_wait_ms)return false;
    state.found_clues=added(state.found_clues);state.seeds=std::min<uint16_t>(99,state.seeds+1);
    state.clue_wait_ms=kClueWaitMs;state.traits[0]=added(state.traits[0]);state.dream=static_cast<uint8_t>(Dream::Garden);
    cancel_event();dirty_=true;return true;
}
bool Model::greet_neighbor(uint64_t now){
    if(!event_live(Activity::Neighbor,now)||event_.neighbor>2)return false;
    const auto who=event_.neighbor;const auto previous=state.neighbor_visits[who];
    state.neighbor_visits[who]=added(previous);state.last_neighbor=who;
    state.traits[2]=added(state.traits[2]);
    if(state.neighbor_visits[who]!=previous&&state.neighbor_visits[who]%3==0&&!state.gift_wait_ms){
        state.seeds=std::min<uint16_t>(99,state.seeds+1);state.gift_wait_ms=kGiftWaitMs;
    }
    cancel_event();dirty_=true;return true;
}
bool Model::record_food(uint32_t receipt,uint8_t item){
    if(item>3||receipt>kPetReceiptLimit||receipt<=state.meals)return false;
    state.meals=receipt;state.food_counts[item]=added(state.food_counts[item]);state.last_food=item;state.dream=static_cast<uint8_t>(Dream::Food);
    state.traits[1]=added(state.traits[1],2);dirty_=true;return true;
}
bool Model::record_pet(uint32_t receipt){
    if(receipt>kPetReceiptLimit||receipt<=state.strokes)return false;
    state.strokes=receipt;state.traits[2]=added(state.traits[2],2);dirty_=true;return true;
}
bool Model::record_game(uint32_t receipt,uint8_t game){
    if(game>3||receipt<=state.games)return false;
    state.games=receipt;state.last_game=game;state.dream=static_cast<uint8_t>(Dream::Game);state.traits[0]=added(state.traits[0],2);dirty_=true;return true;
}
Personality Model::personality() const{
    unsigned highest=0;for(unsigned i=1;i<3;++i)if(state.traits[i]>state.traits[highest])highest=i;
    return state.traits[highest]>=16?static_cast<Personality>(highest):Personality::Curious;
}
uint8_t Model::life_style() const{
    const auto highest=std::max({state.traits[0],state.traits[1],state.traits[2]});
    return highest<16?0:static_cast<uint8_t>(static_cast<unsigned>(personality())+1);
}
int Model::favorite_food() const{
    int highest=0;for(int i=1;i<4;++i)if(state.food_counts[i]>state.food_counts[highest])highest=i;
    return state.food_counts[highest]>=3?highest:-1;
}
bool Model::plant(ch::Scene scene,Plant kind){
    const int group=biome(scene);const auto type=static_cast<unsigned>(kind);
    if(group<0||type<1||type>3||!state.seeds||state.plots[group].kind)return false;
    --state.seeds;state.plots[group].kind=static_cast<uint8_t>(type);state.dream=static_cast<uint8_t>(Dream::Garden);dirty_=true;return true;
}
bool Model::water(ch::Scene scene){
    const int group=biome(scene);if(group<0)return false;
    auto &plot=state.plots[group];if(!plot.kind||plot.water>=2||plot.water_wait_ms||mature(plot))return false;
    ++plot.water;plot.water_wait_ms=kGardenActionWaitMs;state.dream=static_cast<uint8_t>(Dream::Garden);dirty_=true;unlock();return true;
}
bool Model::bask(ch::Scene scene){
    const int group=biome(scene);if(group<0)return false;
    auto &plot=state.plots[group];if(!plot.kind||plot.sun>=1||plot.sun_wait_ms||mature(plot))return false;
    ++plot.sun;plot.sun_wait_ms=kGardenActionWaitMs;state.dream=static_cast<uint8_t>(Dream::Garden);dirty_=true;unlock();return true;
}
bool Model::skin_available(Skin skin) const{const auto index=static_cast<unsigned>(skin);return index<4&&(state.skin_unlocked&(1u<<index));}
bool Model::select_skin(Skin skin,ch::GrowthStage stage){
    if(stage!=ch::GrowthStage::Adult||!skin_available(skin)||state.skin==static_cast<unsigned>(skin))return false;
    state.skin=static_cast<uint8_t>(skin);dirty_=true;return true;
}
bool Model::tick(uint32_t elapsed,uint64_t now,const Context &context){
    if(clock_ready_&&now<clock_)return false;
    if(clock_ready_)elapsed=static_cast<uint32_t>(std::min<uint64_t>(elapsed,now-clock_));
    elapsed=std::min(elapsed,kMaxTickMs);clock_=now;clock_ready_=true;
    state.powered_ms=std::min(ch::kMaxCompanionMs,state.powered_ms+elapsed);
    state.clue_wait_ms=reduced(state.clue_wait_ms,elapsed);state.gift_wait_ms=reduced(state.gift_wait_ms,elapsed);
    for(auto &plot:state.plots)if(plot.kind){
        const bool was=mature(plot);plot.growth_ms=std::min(kPlantMatureMs,plot.growth_ms+elapsed);
        plot.water_wait_ms=reduced(plot.water_wait_ms,elapsed);plot.sun_wait_ms=reduced(plot.sun_wait_ms,elapsed);
        if(!was&&mature(plot))dirty_=true;
    }
    checkpoint_ms_+=elapsed;
    if(checkpoint_ms_>=kCheckpointMs){checkpoint_ms_%=kCheckpointMs;dirty_=true;}
    unlock();
    if(active()&&(!allowed(context)||now<event_.start||now-event_.start>=event_.duration))cancel_event();
    // Ambient waits count only visible healthy free time. Their saved value,
    // like plant time, is checkpointed rather than written on every tick.
    if(allowed(context)&&context.ambient&&!active()){
        state.ambient_wait_ms=reduced(state.ambient_wait_ms,elapsed);
        if(!state.ambient_wait_ms){
            const auto cursor=state.ambient_cursor;state.ambient_cursor=static_cast<uint8_t>((cursor+1)%8);
            const bool clue=(cursor==0||cursor==3||cursor==6)&&!state.clue_wait_ms;
            if(clue){begin(Activity::Clue,now,12000);event_.clue_kind=static_cast<uint8_t>((biome(context.scene)+state.found_clues)%3);event_.target_scene=context.scene;}
            else if(cursor==2)begin(Activity::LeafFace,now,2000);
            else if(cursor==5)begin(Activity::StickyLeaf,now,2300);
            else if(cursor==7)begin(Activity::TailChase,now,2600);
            else {
                begin(Activity::Neighbor,now,10000);
                const bool wet=context.weather==ch::Weather::Rain||context.weather==ch::Weather::Storm||context.weather==ch::Weather::Fog;
                event_.neighbor=static_cast<uint8_t>(night(context)?Neighbor::Firefly:wet||(context.hour>=6&&context.hour<10)?Neighbor::Snail:Neighbor::Bird);
                event_.target_scene=context.scene;
            }
        }
    }
    return dirty_;
}
} // namespace ch_world
