#pragma once
#include "chameleon_state.h"
#include <cstdint>
#include <type_traits>

namespace ch_world {
constexpr int kBiomeCount=6;
constexpr uint32_t kPetReceiptLimit=1000000u;
constexpr uint32_t kPlantMatureMs=60u*60u*1000u;
constexpr uint32_t kGardenActionWaitMs=5u*60u*1000u;
constexpr uint32_t kGiftWaitMs=30u*60u*1000u;
enum class Personality:uint8_t { Curious,Easygoing,Affectionate };
enum class Plant:uint8_t { None,Flower,Mushroom,Fern };
enum class Neighbor:uint8_t { Snail,Bird,Firefly };
enum class Dream:uint8_t { Food,Game,Garden };
enum class Skin:uint8_t { Original,Moss,Moon,Gold };
enum class Activity:uint8_t { None,Travel,Hide,Clue,Neighbor,LeafFace,StickyLeaf,TailChase };
struct Plot {
    uint32_t growth_ms=0,water_wait_ms=0,sun_wait_ms=0;
    uint8_t kind=0,water=0,sun=0,reserved=0;
};
struct State {
    uint64_t powered_ms=0;
    uint32_t meals=0,strokes=0,games=0;
    uint32_t clue_wait_ms=0,gift_wait_ms=0,ambient_wait_ms=45000;
    Plot plots[kBiomeCount]{};
    uint16_t visited_mask=0,seeds=2,found_hide=0,found_clues=0;
    uint16_t neighbor_visits[3]{},traits[3]{},food_counts[4]{};
    uint8_t skin_unlocked=1,skin=0,last_food=0,last_game=0,dream=0;
    uint8_t last_neighbor=0,ambient_cursor=0,reserved=0,reserved_tail[4]{};
};
static_assert(sizeof(Plot)==16&&sizeof(State)==168,"World v1 save layout");
static_assert(std::is_standard_layout<State>::value&&std::is_trivially_copyable<State>::value,"World state must be a stable POD");
static_assert(std::has_unique_object_representations<State>::value,"World save has no hidden padding");
struct Context {
    ch::Scene scene=ch::Scene::Forest;
    ch::GrowthStage stage=ch::GrowthStage::Baby;
    int hour=-1;
    ch::Weather weather=ch::Weather::Unknown;
    bool eligible=false,sleeping=false,ambient=true;
};
struct Event {
    Activity kind=Activity::None;
    uint8_t neighbor=0,clue_kind=0;
    ch::Scene target_scene=ch::Scene::Forest;
    uint64_t start=0;
    uint32_t duration=0;
    bool claimed=false;
};
bool valid_state(const State &saved);
int biome(ch::Scene scene); // -1 for an invalid scene.
ch::Scene biome_scene(int index,bool night=false);
const char *biome_name(int index);
const char *personality_name(Personality value);
const char *plant_name(Plant value);
const char *neighbor_name(Neighbor value);
const char *skin_name(Skin value);
bool mature(const Plot &plot);
int plant_stage(const Plot &plot); // 0 seed, 1 shoot, 2 bud, 3 mature; -1 empty.

class Model {
public:
    State state;
    Model();
    void initialize(uint32_t meals=0,uint32_t strokes=0,uint32_t games=0);
    bool restore(const State &saved); // invalid input leaves the current state intact.
    bool tick(uint32_t elapsed,uint64_t now,const Context &context);
    const Event &event() const { return event_; }
    bool active() const { return event_.kind!=Activity::None; }
    void cancel_event();
    bool visit(ch::Scene scene);
    bool can_travel(ch::Scene from,ch::Scene to) const;
    bool start_travel(ch::Scene from,ch::Scene to,uint64_t now);
    bool start_hide(uint64_t now,const Context &context);
    bool find_hide(uint64_t now);
    bool claim_clue(uint64_t now);
    bool greet_neighbor(uint64_t now);
    bool record_food(uint32_t receipt,uint8_t item);
    bool record_pet(uint32_t receipt);
    bool record_game(uint32_t receipt,uint8_t game);
    Personality personality() const;
    // 0 preserves neutral life behavior until one trait independently reaches
    // 16; formed personalities map to the care model's runtime styles 1..3.
    uint8_t life_style() const;
    int favorite_food() const; // -1 until a food has been served at least three times.
    bool plant(ch::Scene scene,Plant kind);
    bool water(ch::Scene scene);
    bool bask(ch::Scene scene);
    bool select_skin(Skin skin,ch::GrowthStage stage);
    bool skin_available(Skin skin) const;
    unsigned explored_biomes() const;
    bool dirty() const { return dirty_; }
    void clear_dirty() { dirty_=false; }
private:
    Event event_{};
    bool dirty_=false,clock_ready_=false;
    uint64_t clock_=0;
    uint32_t checkpoint_ms_=0;
    void unlock();
    void begin(Activity activity,uint64_t now,uint32_t duration);
    bool event_live(Activity activity,uint64_t now) const;
};
} // namespace ch_world
