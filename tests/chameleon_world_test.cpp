#include "chameleon_world.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include <limits>

using namespace ch_world;
namespace {
int groups=0;
template<class F>void group(const char *name,F run){run();++groups;std::printf("PASS %s\n",name);}
Context visible(){Context c;c.eligible=true;c.hour=12;c.weather=ch::Weather::Clear;return c;}
void step(Model &m,uint64_t &now,uint32_t elapsed,Context c){now+=elapsed;m.tick(elapsed,now,c);assert(valid_state(m.state));}
void start_ambient(Model &m,uint64_t &now,uint8_t cursor,Context c){
    m.cancel_event();m.state.ambient_cursor=cursor;m.state.ambient_wait_ms=1;step(m,now,1,c);
}
}

int main(){
    group("stable independent POD and receipt initialization",[]{
        Model m;m.initialize(123,456,78);assert(sizeof(State)==168&&sizeof(Plot)==16&&valid_state(m.state));
        assert(m.state.seeds==2&&m.state.meals==123&&m.state.strokes==456&&m.state.games==78&&!m.dirty()&&!m.active());
        assert(!m.record_food(123,0)&&!m.record_pet(456)&&!m.record_game(78,0));
    });
    group("all eleven scenes share six stable biomes and invalid scenes are rejected",[]{
        const int expected[]={0,1,0,2,2,3,3,4,4,5,5};
        for(int i=0;i<ch::kSceneCount;++i){const auto s=static_cast<ch::Scene>(i);assert(biome(s)==expected[i]);assert(biome(biome_scene(expected[i],false))==expected[i]&&biome(biome_scene(expected[i],true))==expected[i]);}
        assert(biome(static_cast<ch::Scene>(11))==-1&&biome(static_cast<ch::Scene>(255))==-1);
        Model m;assert(!m.visit(static_cast<ch::Scene>(255))&&!m.can_travel(ch::Scene::Forest,static_cast<ch::Scene>(255)));
    });
    group("exploration marks only first visits and never farms day night seeds",[]{
        Model m;assert(m.visit(ch::Scene::Forest)&&m.state.seeds==2&&m.explored_biomes()==1);
        assert(!m.visit(ch::Scene::Forest));assert(m.visit(ch::Scene::Night)&&m.state.seeds==2);
        assert(m.visit(ch::Scene::Clearing)&&m.state.seeds==3&&m.explored_biomes()==2);
        auto state=m.state;Model loaded;assert(loaded.restore(state));assert(!loaded.visit(ch::Scene::Clearing)&&loaded.state.seeds==3);
        loaded.state.seeds=99;assert(loaded.visit(ch::Scene::Meadow)&&loaded.state.seeds==99);
    });
    group("forest route graph is connected symmetric and respects undiscovered paths",[]{
        Model m;bool seen[kBiomeCount]={true};
        for(int pass=0;pass<kBiomeCount;++pass)for(int a=0;a<kBiomeCount;++a)for(int b=0;b<kBiomeCount;++b){
            assert(m.can_travel(biome_scene(a),biome_scene(b))==m.can_travel(biome_scene(b),biome_scene(a)));
            if(seen[a]&&m.can_travel(biome_scene(a),biome_scene(b)))seen[b]=true;
        }
        for(bool found:seen)assert(found);
        assert(!m.can_travel(ch::Scene::Forest,ch::Scene::FlowerMeadow));assert(!m.can_travel(ch::Scene::Forest,ch::Scene::Night));
        m.visit(ch::Scene::FlowerMeadow);assert(m.can_travel(ch::Scene::Forest,ch::Scene::FlowerNight));
    });
    group("travel is transient and visits are acknowledged by the display at scene switch",[]{
        Model m;auto c=visible();uint64_t now=100;
        assert(m.start_travel(ch::Scene::Forest,ch::Scene::Canopy,now));assert(!m.start_travel(ch::Scene::Forest,ch::Scene::Clearing,now));
        assert(m.event().duration==2600&&m.event().target_scene==ch::Scene::Canopy&&m.state.visited_mask==0);
        step(m,now,1300,c);assert(m.event().kind==Activity::Travel&&m.state.visited_mask==0);
        assert(m.visit(ch::Scene::Canopy));step(m,now,1300,c);assert(!m.active());
        Model loaded;assert(loaded.restore(m.state)&&!loaded.active()&&loaded.state.visited_mask==m.state.visited_mask);
    });
    group("manual hide works with autonomy off and exact deadline has no penalty",[]{
        Model m;auto c=visible();c.ambient=false;uint64_t now=0;
        assert(m.start_hide(now,c));assert(!m.start_hide(now,c));
        step(m,now,14999,c);assert(m.find_hide(now)&&m.state.found_hide==1&&!m.find_hide(now));
        assert(m.start_hide(now,c));const auto seeds=m.state.seeds;step(m,now,15000,c);
        assert(!m.active()&&!m.find_hide(now)&&m.state.seeds==seeds&&m.state.found_hide==1);
    });
    group("sleep and all caller ineligible contexts cancel activities without rewards",[]{
        for(int reason=0;reason<2;++reason){Model m;auto c=visible();uint64_t now=0;assert(m.start_hide(now,c));
            if(reason)c.sleeping=true;else c.eligible=false;step(m,now,1,c);
            assert(!m.active()&&m.state.found_hide==0&&m.state.seeds==2&&!m.start_hide(now,c));}
        Model m;auto c=visible();c.ambient=false;uint64_t now=0;step(m,now,600000,c);assert(!m.active());
    });
    group("eye clue gives one seed and persisted cooldown prevents reboot duplication",[]{
        Model m;auto c=visible();uint64_t now=0;start_ambient(m,now,0,c);
        assert(m.event().kind==Activity::Clue&&m.event().clue_kind<3&&m.claim_clue(now));
        assert(m.state.seeds==3&&m.state.found_clues==1&&m.state.clue_wait_ms==120000&&!m.claim_clue(now));
        Model loaded;assert(loaded.restore(m.state));uint64_t boot=0;start_ambient(loaded,boot,0,c);
        assert(loaded.event().kind==Activity::Neighbor&&!loaded.claim_clue(boot));
        loaded.cancel_event();c.ambient=false;step(loaded,boot,120000,c);c.ambient=true;start_ambient(loaded,boot,0,c);
        assert(loaded.event().kind==Activity::Clue&&loaded.claim_clue(boot)&&loaded.state.found_clues==2);
    });
    group("clue hit after its deadline and seed overflow are handled explicitly",[]{
        Model m;auto c=visible();uint64_t now=0;start_ambient(m,now,0,c);
        assert(!m.claim_clue(now+12000)&&m.state.seeds==2);m.cancel_event();m.state.seeds=99;start_ambient(m,now,0,c);
        assert(m.claim_clue(now)&&m.state.seeds==99&&m.state.found_clues==1);
    });
    group("food pet and game receipts are monotonic bounded and idempotent",[]{
        Model m;m.initialize(100,100,100);
        assert(m.record_food(101,3)&&!m.record_food(101,2)&&!m.record_food(99,0)&&!m.record_food(102,4));
        assert(m.record_pet(101)&&!m.record_pet(101)&&!m.record_pet(100));
        assert(m.record_game(101,2)&&!m.record_game(101,3)&&!m.record_game(102,4));
        assert(m.state.food_counts[3]==1&&m.state.meals==101&&m.state.strokes==101&&m.state.games==101);
        Model loaded;assert(loaded.restore(m.state));assert(!loaded.record_food(101,3)&&!loaded.record_pet(101)&&!loaded.record_game(101,2));
        loaded.state.food_counts[3]=65535;loaded.state.traits[1]=65535;assert(loaded.record_food(kPetReceiptLimit,3));
        assert(loaded.state.food_counts[3]==65535&&loaded.state.traits[1]==65535&&!loaded.record_food(kPetReceiptLimit,3));
    });
    group("favorite food and slowly learned personality remain separate",[]{
        Model m;assert(m.favorite_food()==-1&&m.personality()==Personality::Curious);
        for(uint32_t n=1;n<=3;++n)assert(m.record_food(n,2));
        assert(m.favorite_food()==2&&m.personality()==Personality::Curious);
        for(uint32_t n=4;n<=8;++n)assert(m.record_food(n,2));assert(m.personality()==Personality::Easygoing);
        for(uint32_t n=1;n<=10;++n)assert(m.record_pet(n));assert(m.personality()==Personality::Affectionate);
        for(uint32_t n=1;n<=12;++n)assert(m.record_game(n,0));assert(m.personality()==Personality::Curious);
    });
    group("mixed trait totals never form a personality before an individual threshold",[]{
        Model m;assert(m.life_style()==0);
        const uint16_t mixed[][3]={{8,8,8},{15,15,15},{15,1,0},{0,15,15}};
        for(const auto &scores:mixed){
            for(unsigned i=0;i<3;++i)m.state.traits[i]=scores[i];
            const auto before=m.state;m.clear_dirty();
            assert(m.life_style()==0&&m.personality()==Personality::Curious);
            assert(std::memcmp(&before,&m.state,sizeof(State))==0&&!m.dirty());
        }
    });
    group("each trait forms its own runtime style exactly at sixteen",[]{
        for(unsigned trait=0;trait<3;++trait){
            Model m;m.state.traits[trait]=15;assert(m.life_style()==0);
            m.state.traits[trait]=16;
            assert(m.life_style()==trait+1&&m.personality()==static_cast<Personality>(trait));
            m.state.traits[trait]=65535;assert(m.life_style()==trait+1&&valid_state(m.state));
        }
    });
    group("formed trait ties preserve the existing personality priority",[]{
        struct Sample { uint16_t scores[3];uint8_t style; };
        const Sample samples[]={{{16,16,16},1},{{15,16,16},2},{{16,17,16},2},{{16,16,17},3},{{65535,65535,65535},1}};
        for(const auto &sample:samples){Model m;for(unsigned i=0;i<3;++i)m.state.traits[i]=sample.scores[i];
            assert(m.life_style()==sample.style&&static_cast<unsigned>(m.personality())+1==sample.style);}
    });
    group("restoring the existing world record preserves neutral and formed style semantics",[]{
        const uint16_t scores[][3]={{8,8,8},{15,15,15},{16,0,0},{0,16,0},{0,0,16},{16,16,16}};
        const uint8_t styles[]={0,0,1,2,3,1};
        for(unsigned sample=0;sample<6;++sample){
            Model original;for(unsigned i=0;i<3;++i)original.state.traits[i]=scores[sample][i];
            const auto saved=original.state;Model restored;
            assert(sizeof(State)==168&&restored.restore(saved)&&restored.life_style()==styles[sample]);
            assert(std::memcmp(&saved,&restored.state,sizeof(State))==0&&!restored.dirty());
        }
    });
    group("actual care receipts form styles only after sufficient independent experiences",[]{
        Model m;
        for(uint32_t receipt=1;receipt<=7;++receipt){assert(m.record_food(receipt,2));assert(m.life_style()==0);}
        assert(m.record_food(8,2)&&m.life_style()==2);
        assert(!m.record_food(8,2)&&m.life_style()==2);
        for(uint32_t receipt=1;receipt<=8;++receipt)assert(m.record_pet(receipt));
        assert(m.life_style()==2&&m.record_pet(9)&&m.life_style()==3);
        for(uint32_t receipt=1;receipt<=9;++receipt)assert(m.record_game(receipt,0));
        assert(m.life_style()==1); // Equal 18 scores retain the curious-first tie rule.
    });
    group("pet receipts are bounded on load initialization and new events",[]{
        Model m;m.initialize(UINT32_MAX,UINT32_MAX,0);assert(valid_state(m.state)&&m.state.meals==kPetReceiptLimit&&m.state.strokes==kPetReceiptLimit);
        Model fresh;const auto before=fresh.state;
        assert(!fresh.record_food(kPetReceiptLimit+1,0)&&!fresh.record_food(UINT32_MAX,0)&&!fresh.record_pet(kPetReceiptLimit+1)&&!fresh.record_pet(UINT32_MAX));
        assert(std::memcmp(&fresh.state,&before,sizeof(State))==0);
        for(uint32_t invalid:{kPetReceiptLimit+1,UINT32_MAX})for(bool pet:{false,true}){auto state=before;if(pet)state.strokes=invalid;else state.meals=invalid;assert(!valid_state(state)&&!fresh.restore(state));}
        assert(fresh.record_food(kPetReceiptLimit,0)&&fresh.record_pet(kPetReceiptLimit)&&valid_state(fresh.state));
    });
    group("six independent gardens share day night plots and planting consumes one seed",[]{
        Model m;assert(!m.plant(ch::Scene::Forest,Plant::None));assert(m.plant(ch::Scene::Forest,Plant::Flower));
        assert(m.state.seeds==1&&m.state.plots[0].kind==1&&plant_stage(m.state.plots[0])==0);
        assert(!m.plant(ch::Scene::Night,Plant::Mushroom)&&m.state.seeds==1);
        assert(m.plant(ch::Scene::FlowerMeadow,Plant::Fern)&&m.state.seeds==0);
        assert(!m.plant(ch::Scene::Canopy,Plant::Mushroom)&&!m.water(ch::Scene::Canopy)&&!m.bask(ch::Scene::Canopy));
        assert(!m.plant(static_cast<ch::Scene>(255),Plant::Flower));
    });
    group("water and sunshine require real cooldown and maturity requires both care and time",[]{
        Model m;uint64_t now=0;Context c;assert(m.plant(ch::Scene::Forest,Plant::Mushroom));
        assert(m.water(ch::Scene::Night)&&!m.water(ch::Scene::Forest)&&m.bask(ch::Scene::Forest));
        assert(!m.bask(ch::Scene::Forest));step(m,now,kGardenActionWaitMs-1,c);assert(!m.water(ch::Scene::Forest));
        step(m,now,1,c);assert(m.water(ch::Scene::Forest));assert(!mature(m.state.plots[0]));
        step(m,now,kPlantMatureMs-kGardenActionWaitMs-1,c);assert(!mature(m.state.plots[0])&&plant_stage(m.state.plots[0])==2);
        step(m,now,1,c);assert(mature(m.state.plots[0])&&plant_stage(m.state.plots[0])==3);
        assert(!m.water(ch::Scene::Forest)&&!m.bask(ch::Scene::Forest)&&!m.plant(ch::Scene::Forest,Plant::Fern));
    });
    group("time alone cannot mature a neglected plot but late care completes it",[]{
        Model m;Context c;uint64_t now=0;m.plant(ch::Scene::FlowerMeadow,Plant::Flower);step(m,now,kPlantMatureMs,c);
        assert(!mature(m.state.plots[3])&&plant_stage(m.state.plots[3])==2);
        m.water(ch::Scene::FlowerNight);m.bask(ch::Scene::FlowerMeadow);step(m,now,kGardenActionWaitMs,c);
        assert(m.water(ch::Scene::FlowerMeadow)&&mature(m.state.plots[3]));
    });
    group("plants advance while sleeping or dark without wall clock offline catch up",[]{
        Model m;uint64_t now=0;Context c;c.sleeping=true;m.plant(ch::Scene::Canopy,Plant::Fern);
        step(m,now,600000,c);const auto saved=m.state;Model restored;assert(restored.restore(saved));
        assert(restored.state.plots[5].growth_ms==600000&&restored.state.powered_ms==600000);
        assert(std::memcmp(&saved,&restored.state,sizeof(State))==0);
        uint64_t boot=0;step(restored,boot,1,c);assert(restored.state.plots[5].growth_ms==600001&&!restored.active());
    });
    group("all six gardens mature independently and remain after visiting other scenes",[]{
        Model m;m.state.seeds=6;Context c;uint64_t now=0;
        for(int i=0;i<kBiomeCount;++i){const auto scene=biome_scene(i);assert(m.plant(scene,static_cast<Plant>(1+i%3)));assert(m.water(scene)&&m.bask(scene));}
        step(m,now,kGardenActionWaitMs,c);for(int i=0;i<kBiomeCount;++i)assert(m.water(biome_scene(i,true)));
        step(m,now,kPlantMatureMs,c);for(int i=0;i<kBiomeCount;++i)assert(mature(m.state.plots[i]));
        auto saved=m.state;Model loaded;assert(loaded.restore(saved));for(int i=0;i<ch::kSceneCount;++i)loaded.visit(static_cast<ch::Scene>(i));
        for(int i=0;i<kBiomeCount;++i)assert(std::memcmp(&saved.plots[i],&loaded.state.plots[i],sizeof(Plot))==0);
    });
    group("neighbor choice responds to rain daylight and manual night scenes",[]{
        Model m;uint64_t now=0;auto c=visible();
        start_ambient(m,now,1,c);assert(m.event().kind==Activity::Neighbor&&m.event().neighbor==static_cast<unsigned>(Neighbor::Bird));
        c.weather=ch::Weather::Rain;start_ambient(m,now,1,c);assert(m.event().neighbor==static_cast<unsigned>(Neighbor::Snail));
        c.hour=21;start_ambient(m,now,1,c);assert(m.event().neighbor==static_cast<unsigned>(Neighbor::Firefly));
        c.hour=-1;c.scene=ch::Scene::MosswoodNight;start_ambient(m,now,1,c);assert(m.event().neighbor==static_cast<unsigned>(Neighbor::Firefly));
        c.hour=8;c.weather=ch::Weather::Clear;start_ambient(m,now,1,c);assert(m.event().neighbor==static_cast<unsigned>(Neighbor::Snail));
    });
    group("neighbor greeting is once per visit with persisted gift throttle",[]{
        Model m;uint64_t now=0;auto c=visible();
        for(int i=1;i<=3;++i){start_ambient(m,now,1,c);assert(m.greet_neighbor(now)&&!m.greet_neighbor(now));}
        assert(m.state.neighbor_visits[1]==3&&m.state.seeds==3&&m.state.gift_wait_ms==kGiftWaitMs);
        Model loaded;assert(loaded.restore(m.state));now=0;
        for(int i=0;i<3;++i){start_ambient(loaded,now,1,c);assert(loaded.greet_neighbor(now));}
        assert(loaded.state.neighbor_visits[1]==6&&loaded.state.seeds==3&&loaded.state.gift_wait_ms>0);
        c.ambient=false;step(loaded,now,kGiftWaitMs,c);c.ambient=true;
        for(int i=0;i<3;++i){start_ambient(loaded,now,1,c);assert(loaded.greet_neighbor(now));}
        assert(loaded.state.neighbor_visits[1]==9&&loaded.state.seeds==4);
    });
    group("dream follows the most recent real meal game or planting",[]{
        Model m;m.record_food(1,3);assert(m.state.dream==static_cast<unsigned>(Dream::Food)&&m.state.last_food==3);
        m.record_game(1,2);assert(m.state.dream==static_cast<unsigned>(Dream::Game)&&m.state.last_game==2);
        m.plant(ch::Scene::Forest,Plant::Fern);assert(m.state.dream==static_cast<unsigned>(Dream::Garden));
        assert(!m.record_food(1,0)&&m.state.dream==static_cast<unsigned>(Dream::Garden));
        m.record_food(2,1);assert(m.state.dream==static_cast<unsigned>(Dream::Food)&&m.state.last_food==1);
    });
    group("rare accidents use distinct events with at least two minute gaps",[]{
        Model m;uint64_t now=0;auto c=visible();
        const Activity expected[]={Activity::LeafFace,Activity::StickyLeaf,Activity::TailChase};const uint8_t cursors[]={2,5,7};
        for(int i=0;i<3;++i){start_ambient(m,now,cursors[i],c);assert(m.event().kind==expected[i]&&m.state.ambient_wait_ms>=120000);
            const auto event=m.event();step(m,now,event.duration,c);assert(!m.active());step(m,now,100000,c);assert(!m.active());}
    });
    group("adult skins unlock only through distinct exploration night scenes and a grown flower garden",[]{
        Model m;assert(m.skin_available(Skin::Original)&&!m.skin_available(Skin::Moss)&&!m.select_skin(Skin::Moss,ch::GrowthStage::Adult));
        m.visit(ch::Scene::Forest);m.visit(ch::Scene::Night);m.visit(ch::Scene::Meadow);assert(!m.skin_available(Skin::Moss));
        m.visit(ch::Scene::FlowerMeadow);assert(m.skin_available(Skin::Moss));
        assert(!m.select_skin(Skin::Moss,ch::GrowthStage::Baby)&&!m.select_skin(Skin::Moss,ch::GrowthStage::Teen));
        assert(m.select_skin(Skin::Moss,ch::GrowthStage::Adult)&&!m.select_skin(Skin::Moss,ch::GrowthStage::Adult));
        m.visit(ch::Scene::MeadowNight);assert(!m.skin_available(Skin::Moon));m.visit(ch::Scene::FlowerNight);assert(m.skin_available(Skin::Moon));
        assert(!m.skin_available(Skin::Gold));m.plant(ch::Scene::FlowerMeadow,Plant::Flower);m.water(ch::Scene::FlowerNight);m.bask(ch::Scene::FlowerMeadow);
        Context c;uint64_t now=0;step(m,now,kGardenActionWaitMs,c);m.water(ch::Scene::FlowerMeadow);step(m,now,kPlantMatureMs,c);
        assert(m.skin_available(Skin::Gold)&&m.select_skin(Skin::Gold,ch::GrowthStage::Adult));
        Model loaded;assert(loaded.restore(m.state)&&loaded.state.skin==3&&loaded.state.skin_unlocked==15);
    });
    group("five minute checkpoints avoid per second flash dirtiness",[]{
        Model m;Context c;uint64_t now=0;m.plant(ch::Scene::Forest,Plant::Fern);m.water(ch::Scene::Forest);m.clear_dirty();
        for(int i=0;i<299;++i){step(m,now,1000,c);assert(!m.dirty());}
        step(m,now,1000,c);assert(m.dirty());m.clear_dirty();step(m,now,1000,c);assert(!m.dirty());
        assert(m.state.plots[0].growth_ms==301000&&m.state.plots[0].water_wait_ms==0);
    });
    group("rollback duplicate ticks huge elapsed and maximum clock cannot wrap state",[]{
        Model m;Context c;uint64_t now=1000;assert(!m.tick(1000,now,c));const auto powered=m.state.powered_ms;
        assert(!m.tick(5000,999,c)&&m.state.powered_ms==powered);assert(!m.tick(1000,now,c)&&m.state.powered_ms==powered);
        m.tick(UINT32_MAX,UINT64_MAX,c);assert(valid_state(m.state)&&m.state.powered_ms==powered+6u*60u*60u*1000u);
        const auto final=m.state.powered_ms;m.tick(UINT32_MAX,UINT64_MAX,c);assert(m.state.powered_ms==final);
        Model saturated;saturated.state.powered_ms=ch::kMaxCompanionMs;saturated.tick(UINT32_MAX,UINT64_MAX,c);assert(saturated.state.powered_ms==ch::kMaxCompanionMs&&valid_state(saturated.state));
    });
    group("invalid saves are rejected intact rather than normalized or discarded",[]{
        Model m;m.visit(ch::Scene::Forest);const auto original=m.state;
        for(int field=0;field<18;++field){auto bad=original;
            switch(field){case 0:bad.reserved=1;break;case 1:bad.reserved_tail[3]=1;break;case 2:bad.seeds=100;break;case 3:bad.visited_mask=1u<<15;break;
            case 4:bad.skin_unlocked=0;break;case 5:bad.skin_unlocked=17;break;case 6:bad.skin=1;break;case 7:bad.last_food=4;break;case 8:bad.last_game=4;break;
            case 9:bad.dream=3;break;case 10:bad.last_neighbor=3;break;case 11:bad.ambient_cursor=8;break;case 12:bad.clue_wait_ms=120001;break;
            case 13:bad.gift_wait_ms=kGiftWaitMs+1;break;case 14:bad.plots[0].kind=4;break;case 15:bad.plots[0].growth_ms=1;break;
            case 16:bad.plots[0].kind=1;bad.plots[0].water=3;break;case 17:bad.powered_ms=ch::kMaxCompanionMs+1;break;}
            assert(!valid_state(bad)&&!m.restore(bad)&&std::memcmp(&m.state,&original,sizeof(State))==0);
        }
    });
    std::printf("world checks: %d groups passed\n",groups);
}
