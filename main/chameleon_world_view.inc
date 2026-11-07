// Included inside chameleon_ui.cpp's private LVGL namespace. This keeps the
// forest pages and actor overlays together without exporting UI internals.
ch_world::Model wild_model;
ch_world_store::Store wild_store;
bool wild_storage_ok=false,wild_travel_switched=false,wild_travel_auto=false;
uint64_t wild_last_save=0;
uint64_t wild_message_until=0;
uint64_t wild_seed_until=0;
lv_obj_t *wild_gate=nullptr,*wild_clue=nullptr,*wild_neighbor=nullptr,*wild_neighbor_hit=nullptr;
lv_obj_t *wild_plant=nullptr,*wild_token=nullptr,*wild_gaze=nullptr,*wild_dream=nullptr,*wild_dream_content=nullptr,*wild_wipe=nullptr;
lv_obj_t *wild_note=nullptr,*wild_detail=nullptr,*wild_preview=nullptr,*wild_cards[6]{};
lv_obj_t *wild_water_button=nullptr,*wild_sun_button=nullptr;
int wild_dream_kind=-1,wild_dream_item=-1,wild_pending_skin=0,wild_preview_skin=-1;
lv_obj_t *wild_skin_apply=nullptr;
bool wild_uncertain(){return wild_store.last_save_status()==ch_world_store::SaveStatus::Uncertain;}
const char *wild_storage_message(){return wild_uncertain()?"保存结果待确认，重启后查看":"森林生活记录不可用，原数据已保留";}
void wild_visible(lv_obj_t *object,bool show);
void wild_gate_state(bool show){
 wild_visible(wild_gate,show);
 if(page!=Page::Home||!need_label)return;
 auto *needs=lv_obj_get_parent(need_label);const int x=show?104:98,width=show?124:270;
 if(lv_obj_get_x(needs)!=x||lv_obj_get_width(needs)!=width){
  lv_obj_set_pos(needs,x,350);lv_obj_set_size(needs,width,30);lv_obj_set_ext_click_area(needs,show?7:6);
  lv_obj_set_width(need_label,width);lv_obj_center(need_label);
 }
 set_label_text(need_label,show?"照顾状态":need_summary());
 if(show)lv_obj_move_foreground(wild_gate);
}
void wild_hide_gate(){wild_gate_state(false);}

bool wild_page_active(){return page>=Page::WorldHub&&page<=Page::WorldSkins;}
bool wild_say(const char *text){if(wild_page_active()&&wild_note){set_label_text(wild_note,text);wild_message_until=now_ms()+4000;return true;}return false;}
void wild_visible(lv_obj_t *object,bool show){if(object){const bool hidden=lv_obj_has_flag(object,LV_OBJ_FLAG_HIDDEN);if(show&&hidden)lv_obj_remove_flag(object,LV_OBJ_FLAG_HIDDEN);else if(!show&&!hidden)lv_obj_add_flag(object,LV_OBJ_FLAG_HIDDEN);}}
void wild_refresh();
bool wild_save(bool force){
 if(!wild_storage_ok||!wild_store.writable())return false;
 if(!force&&(!wild_model.dirty()||now_ms()-wild_last_save<(screen_dimmed?30000u:5000u)))return true;
 if(!wild_store.save(wild_model.state)){wild_storage_ok=false;wild_cancel();say(wild_storage_message());if(wild_page_active())wild_refresh();return false;}
 wild_model.clear_dirty();wild_last_save=now_ms();return true;
}
void wild_load(bool ready){
 wild_model.initialize(model.state.meals,model.state.strokes);wild_last_save=0;wild_seed_until=0;
 auto state=wild_model.state;const auto status=wild_store.open(ready&&storage_ok,state);
 wild_storage_ok=status==ch_world_store::LoadStatus::Fresh||status==ch_world_store::LoadStatus::Loaded;
 if(status==ch_world_store::LoadStatus::Loaded)wild_model.restore(state);
 if(wild_storage_ok){wild_model.visit(ch::effective_scene(model.state,hw.time_valid?hw.hour:-1));if(wild_model.dirty())wild_save(true);}
}
bool wild_commit(const ch_world::Model &before){
 if(wild_save(true)){if(wild_model.state.seeds>before.state.seeds)wild_seed_until=now_ms()+4000;return true;}
 // An error after set_blob may already be durable. Keep the candidate
 // quarantined and read-only until normal boot recovery reads actual Flash.
 if(!wild_uncertain())wild_model=before;
 wild_cancel();return false;
}
void wild_visit(){const auto seeds=wild_model.state.seeds;if(wild_storage_ok&&wild_model.visit(ch::effective_scene(model.state,hw.time_valid?hw.hour:-1))&&wild_save(true)&&wild_model.state.seeds>seeds)wild_seed_until=now_ms()+4000;}
void wild_record_food(uint8_t food){if(storage_ok&&wild_storage_ok&&wild_model.record_food(model.state.meals,food)&&wild_save(true)&&wild_model.favorite_food()==food)animate(ch::Pose::Happy,1000);}
void wild_record_pet(){if(storage_ok&&wild_storage_ok&&wild_model.record_pet(model.state.strokes))wild_save(true);}
void wild_record_game(uint8_t game){if(storage_ok&&wild_storage_ok&&wild_model.state.games<UINT32_MAX&&wild_model.record_game(wild_model.state.games+1,game))wild_save(true);}
void wild_cancel(){wild_model.cancel_event();wild_travel_switched=false;wild_visible(wild_clue,false);wild_visible(wild_neighbor_hit,false);wild_hide_gate();}
void wild_input(){if(!wild_model.active())wild_model.cancel_event();}
void wild_reset_view(){
 wild_gate=wild_clue=wild_neighbor=wild_neighbor_hit=wild_plant=wild_token=wild_gaze=wild_dream=wild_dream_content=wild_wipe=nullptr;
 wild_note=wild_detail=wild_preview=wild_water_button=wild_sun_button=wild_skin_apply=nullptr;wild_preview_skin=-1;wild_message_until=0;for(auto &card:wild_cards)card=nullptr;
 wild_dream_kind=wild_dream_item=-1;
}
lv_obj_t *wild_image(lv_obj_t *parent){
 auto *image=lv_image_create(parent);lv_image_set_pivot(image,0,0);lv_image_set_antialias(image,false);lv_image_set_scale(image,512);
 lv_obj_remove_flag(image,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(image,LV_OBJ_FLAG_HIDDEN);return image;
}
void wild_art(lv_obj_t *image,const lv_image_dsc_t *source,int x,int y,int scale=512){
 if(!image||!source){wild_visible(image,false);return;}
 if(lv_image_get_src(image)!=source)lv_image_set_src(image,source);
 if(lv_image_get_scale_x(image)!=scale)lv_image_set_scale(image,scale);
 if(lv_obj_get_x(image)!=x||lv_obj_get_y(image)!=y)lv_obj_set_pos(image,x,y);
 wild_visible(image,true);
}
void wild_create(){
 wild_plant=wild_image(world);lv_obj_move_to_index(wild_plant,lv_obj_get_index(face));
 wild_neighbor=wild_image(world);wild_token=wild_image(world);
 wild_gaze=lv_line_create(world);lv_obj_set_style_line_color(wild_gaze,lv_color_hex(0xffe87b),0);lv_obj_set_style_line_width(wild_gaze,2,0);wild_visible(wild_gaze,false);
 wild_clue=button(lv_screen_active(),"",320,128,48,44,WorldClue);lv_obj_set_style_bg_opa(wild_clue,0,0);lv_obj_set_ext_click_area(wild_clue,4);
 auto *clue_art=wild_image(wild_clue);wild_art(clue_art,ch_world_art::sprite(ch_world_art::Sprite::Clue),8,6);wild_visible(wild_clue,false);
 wild_neighbor_hit=button(lv_screen_active(),"",0,0,64,44,WorldGreet);lv_obj_set_style_bg_opa(wild_neighbor_hit,0,0);wild_visible(wild_neighbor_hit,false);
 wild_gate=button(lv_screen_active(),"森林探索",242,350,120,30,WorldHub);lv_obj_set_ext_click_area(wild_gate,7);wild_visible(wild_gate,false);
 wild_dream=box(world,0,0,54,44,0xf7f1d9,9,230);lv_obj_set_style_border_color(wild_dream,lv_color_hex(0x647d56),0);lv_obj_set_style_border_width(wild_dream,2,0);
 wild_dream_content=box(wild_dream,10,6,34,32,0,0,0);wild_visible(wild_dream,false);
 wild_wipe=box(world,0,0,466,466,0x315c46,0,0);wild_visible(wild_wipe,false);
}
const char *wild_activity_reason(uint64_t now){
 if(!wild_storage_ok)return wild_storage_message();
 if(screen_dimmed)return "短按侧键唤醒后，再来玩吧";
 if(alarm.ringing())return "先处理闹钟提醒";
 if(model.state.sleeping)return "先叫醒它，再来探索";
 if(model.state.sick||model.state.health<40)return "先治疗或恢复健康，再来玩";
 if(model.starving())return "先吃点小虫，再来玩";
 if(model.state.mood<35)return "心情不太好，先摸摸它";
 if(model.busy(now)||game_capture_active(now)||now<manual_until)return "先等当前互动结束";
 if(active_encounter>=0)return "先处理眼前的森林偶遇";
 return nullptr;
}
ch_world::Context wild_context(){
 ch_world::Context context;context.scene=rendered_scene;context.stage=model.stage();context.hour=hw.time_valid?hw.hour:-1;context.weather=world_weather();
 context.sleeping=model.state.sleeping;
 context.eligible=page==Page::Home&&wild_activity_reason(now_ms())==nullptr;
 context.ambient=model.state.auto_life&&context.weather!=ch::Weather::Rain&&context.weather!=ch::Weather::Storm;
 return context;
}
void wild_footer(){btn(page==Page::WorldHub?"返回场景":"森林生活",126,400,98,36,page==Page::WorldHub?Scenes:WorldHub);btn("首页",242,400,98,36,Home);}
void wild_button_text(lv_obj_t *button,const char *text){
 if(!button)return;
 auto *caption=lv_obj_get_child(button,0);
 if(std::strcmp(lv_label_get_text(caption),text)){set_label_text(caption,text);lv_obj_update_layout(caption);lv_obj_center(caption);}
}
void wild_garden_action(lv_obj_t *button,const char *name,bool complete,uint32_t wait){
 if(!button)return;
 char text[80];
 if(complete)std::snprintf(text,sizeof(text),"%s\n已完成",name);
 else if(wait){const auto seconds=(wait+999)/1000;std::snprintf(text,sizeof(text),"%s\n等待 %02lu:%02lu",name,static_cast<unsigned long>(seconds/60),static_cast<unsigned long>(seconds%60));}
 else std::snprintf(text,sizeof(text),"%s",name);
 wild_button_text(button,text);auto *caption=lv_obj_get_child(button,0);if(lv_obj_get_style_align(caption,LV_PART_MAIN)!=LV_ALIGN_TOP_LEFT)lv_obj_set_align(caption,LV_ALIGN_TOP_LEFT);const int width=lv_obj_get_width(button)-24;if(lv_obj_get_width(caption)!=width)lv_obj_set_width(caption,width);lv_obj_update_layout(caption);const int y=(lv_obj_get_height(button)-lv_obj_get_height(caption))/2;if(lv_obj_get_x(caption)!=21||lv_obj_get_y(caption)!=y)lv_obj_set_pos(caption,21,y);
 if(complete||wait)lv_obj_add_state(button,LV_STATE_DISABLED);else lv_obj_remove_state(button,LV_STATE_DISABLED);
}
void wild_garden_mark_cb(lv_event_t *event){
 auto *button=static_cast<lv_obj_t *>(lv_event_get_current_target(event));const char *text=lv_label_get_text(lv_obj_get_child(button,0));
 const bool done=std::strstr(text,"已完成"),waiting=std::strstr(text,"等待");lv_area_t area;lv_obj_get_coords(button,&area);
 const auto mark=done?UiMark::Check:waiting?UiMark::Wait:static_cast<UiMark>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
 ui_mark_draw(lv_event_get_layer(event),mark,area.x1+6,area.y1+7,2,lv_color_hex(waiting?0x8a632b:GREEN));
}
void wild_skin_cards(){
 unsigned nights=0;for(unsigned scene=0;scene<ch::kSceneCount;++scene)if(ch::is_night_scene(static_cast<ch::Scene>(scene))&&(wild_model.state.visited_mask&(1u<<scene)))++nights;
 bool grown=false;for(const auto &plot:wild_model.state.plots)grown|=ch_world::mature(plot);
 for(int i=0;i<4;++i)if(wild_cards[i]){
  const bool selected=wild_pending_skin==i,unlocked=wild_model.skin_available(static_cast<ch_world::Skin>(i));char text[130],progress[48];
  if(i==0)std::snprintf(progress,sizeof(progress),"一直都在");
  else if(i==1)std::snprintf(progress,sizeof(progress),"栖地 %u/3",std::min(3u,wild_model.explored_biomes()));
  else if(i==2)std::snprintf(progress,sizeof(progress),"夜景 %u/3",std::min(3u,nights));
  else std::snprintf(progress,sizeof(progress),grown?"花地 0/1":"植物 0/1");
  const char *status=wild_model.state.skin==i?"正在使用":selected&&unlocked?"预览中":unlocked?"已经收集":progress;
  std::snprintf(text,sizeof(text),"%s\n%s",ch_world::skin_name(static_cast<ch_world::Skin>(i)),status);wild_button_text(wild_cards[i],text);
  const auto color=lv_color_hex(selected?GREEN:SOFT),ink=lv_color_hex(selected?0xfffee3:INK);
  if(!lv_color_eq(lv_obj_get_style_bg_color(wild_cards[i],LV_PART_MAIN),color)){lv_obj_set_style_bg_color(wild_cards[i],color,0);lv_obj_set_style_bg_color(wild_cards[i],lv_color_mix(lv_color_hex(INK),color,45),LV_STATE_PRESSED);}
  auto *caption=lv_obj_get_child(wild_cards[i],0);if(!lv_color_eq(lv_obj_get_style_text_color(caption,LV_PART_MAIN),ink))lv_obj_set_style_text_color(caption,ink,0);
 }
 if(wild_preview&&wild_preview_skin!=wild_pending_skin){
  const auto *source=ch_stages[CH_STAGE_ADULT].animations[CH_IDLE].frames[0];
  wild_art(wild_preview,ch_mood::frame(source,ch_mood::Tone::Original,CH_STAGE_ADULT,false,static_cast<uint8_t>(wild_pending_skin)),161,105,288);wild_preview_skin=wild_pending_skin;
 }
 if(wild_skin_apply){const bool unlocked=wild_model.skin_available(static_cast<ch_world::Skin>(wild_pending_skin)),adult=model.stage()==ch::GrowthStage::Adult,same=wild_model.state.skin==wild_pending_skin;
  wild_button_text(wild_skin_apply,!adult?"成年后可用":!unlocked?"尚未解锁":same?"正在使用":"使用花纹");
  if(!adult||!unlocked||same)lv_obj_add_state(wild_skin_apply,LV_STATE_DISABLED);else lv_obj_remove_state(wild_skin_apply,LV_STATE_DISABLED);
 }
}

void wild_refresh(){
 if(!wild_note)return;
 if(!wild_storage_ok){
  for(auto *card:wild_cards)if(card)lv_obj_add_state(card,LV_STATE_DISABLED);
  if(wild_water_button)lv_obj_add_state(wild_water_button,LV_STATE_DISABLED);
  if(wild_sun_button)lv_obj_add_state(wild_sun_button,LV_STATE_DISABLED);
  if(wild_skin_apply)lv_obj_add_state(wild_skin_apply,LV_STATE_DISABLED);
  if(page==Page::WorldSkins){wild_visible(wild_preview,false);lv_obj_set_y(wild_note,163);}
  set_label_text(wild_note,wild_uncertain()?"保存结果待确认\n重启设备后查看实际记录":"森林生活记录不可用\n原数据已保留");return;
 }
 if(page==Page::WorldSkins)wild_skin_cards();
 if(page==Page::WorldGarden){
  const auto &plot=wild_model.state.plots[std::max(0,ch_world::biome(rendered_scene))];
  if(plot.kind){
   wild_garden_action(wild_water_button,"收露水",plot.water>=2||ch_world::mature(plot),plot.water_wait_ms);
   wild_garden_action(wild_sun_button,"晒太阳",plot.sun>=1||ch_world::mature(plot),plot.sun_wait_ms);
   wild_art(wild_preview,ch_world_art::plant(plot.kind-1,ch_world::plant_stage(plot)),201,143,1024);
   set_label_text_fmt(wild_detail,"%s · %s",ch_world::plant_name(static_cast<ch_world::Plant>(plot.kind)),ch_world::mature(plot)?"已经长大":"慢慢生长中");
  }
 }
 if(now_ms()<wild_message_until)return;
 if(page==Page::WorldHub)set_label_text_fmt(wild_note,"已探索 %u/6 · 种子 %u\n%s的小伙伴",wild_model.explored_biomes(),static_cast<unsigned>(wild_model.state.seeds),ch_world::personality_name(wild_model.personality()));
 else if(page==Page::WorldMap)set_label_text(wild_note,"沿相通的小路探索\n有脚印的地方可以再次回访");
 else if(page==Page::WorldGarden){
  const int group=ch_world::biome(rendered_scene);const auto &plot=wild_model.state.plots[group<0?0:group];
  if(!plot.kind)set_label_text_fmt(wild_note,"种子 %u · 选择一颗种下\n每个栖息地都能留一株植物",static_cast<unsigned>(wild_model.state.seeds));
  else if(ch_world::mature(plot))set_label_text(wild_note,"已经长大，会一直留在这里\n再去另一片森林种下新植物吧");
  else set_label_text_fmt(wild_note,"收露 %u/2 · 晒叶 %u/1\n开机生长还需 %lu 分钟",static_cast<unsigned>(plot.water),static_cast<unsigned>(plot.sun),static_cast<unsigned long>((ch_world::kPlantMatureMs-plot.growth_ms+59999)/60000));
 }else if(page==Page::WorldPersonality){
  const int favorite=wild_model.favorite_food();set_label_text_fmt(wild_note,"最爱的小虫：%s\n找回伪装 %u 次 · 发现线索 %u 次",favorite<0?"还在慢慢了解":ch::item_name(static_cast<ch::Item>(favorite)),static_cast<unsigned>(wild_model.state.found_hide),static_cast<unsigned>(wild_model.state.found_clues));
 }else if(page==Page::WorldNeighbors)set_label_text(wild_note,"主页空闲时邻居会来拜访\n点一下它，熟悉后会带小种子");
 else if(page==Page::WorldSkins)set_label_text(wild_note,"点选花纹，预览后使用");
}
void wild_page(Page next){
 panel();
 const char *heading=next==Page::WorldHub?"森林生活":next==Page::WorldMap?"森林地图":next==Page::WorldGarden?"卷尾苗圃":next==Page::WorldPersonality?"小性格":next==Page::WorldNeighbors?"森林邻居":"成年花纹";
 btn("‹",91,52,35,35,next==Page::WorldHub?Menu:WorldHub);label(lv_screen_active(),heading,134,53,198);wild_note=label(lv_screen_active(),"",109,343,248);ui_feedback(wild_note);
 if(next==Page::WorldHub){
  const char *names[]={"森林地图","伪装捉迷藏","卷尾苗圃","小性格","森林邻居","成年花纹"};
  const int commands[]={WorldMap,WorldHide,WorldGarden,WorldPersonality,WorldNeighbors,WorldSkins};
  const UiMark marks[]={UiMark::Map,UiMark::Eye,UiMark::Plant,UiMark::Heart,UiMark::Bird,UiMark::Pattern};
  for(int i=0;i<6;++i){wild_cards[i]=btn(names[i],105+(i%2)*134,113+(i/2)*76,122,62,commands[i],i==0?GREEN:SOFT);auto *caption=lv_obj_get_child(wild_cards[i],0);lv_obj_set_align(caption,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(caption,0,35);ui_mark(wild_cards[i],marks[i],49,6,3,i==0?0xffe69c:0x7ca34a,true);}
 }else if(next==Page::WorldMap){
  const int current=ch_world::biome(rendered_scene);
  for(int i=0;i<6;++i){
   const auto scene=ch_world::biome_scene(i,ch::is_night_scene(rendered_scene));const bool seen=wild_model.state.visited_mask&((1u<<static_cast<unsigned>(ch_world::biome_scene(i,false)))|(1u<<static_cast<unsigned>(ch_world::biome_scene(i,true))));
   const bool route=wild_model.can_travel(rendered_scene,scene);char text[100];std::snprintf(text,sizeof(text),"%s\n%s",ch_world::biome_name(i),current==i?"在这里":seen?"已有脚印":route?"小路相通":"尚未发现");
   wild_cards[i]=btn(text,105+(i%2)*134,113+(i/2)*76,122,62,WorldTravelBase+i,current==i?GREEN:SOFT);
   if(current==i)lv_obj_remove_flag(wild_cards[i],LV_OBJ_FLAG_CLICKABLE);else if(!route)lv_obj_add_state(wild_cards[i],LV_STATE_DISABLED);
  }
 }else if(next==Page::WorldGarden){
  const int group=std::max(0,ch_world::biome(rendered_scene));const auto &plot=wild_model.state.plots[group];
  label(lv_screen_active(),ch_world::biome_name(group),112,103,242);wild_preview=wild_image(lv_screen_active());
  const auto *image=plot.kind?ch_world_art::plant(plot.kind-1,ch_world::plant_stage(plot)):ch_world_art::sprite(ch_world_art::Sprite::Seed);wild_art(wild_preview,image,201,143,1024);
  if(!plot.kind){
   wild_cards[0]=btn("种小花",92,230,88,44,WorldPlantBase+1);wild_cards[1]=btn("种蘑菇",189,230,88,44,WorldPlantBase+2);wild_cards[2]=btn("种蕨叶",286,230,88,44,WorldPlantBase+3);
   label(lv_screen_active(),"卷尾护着种子，留在这片森林",101,291,264);
  }else{
   wild_detail=label(lv_screen_active(),"",109,218,248);set_label_text_fmt(wild_detail,"%s · %s",ch_world::plant_name(static_cast<ch_world::Plant>(plot.kind)),ch_world::mature(plot)?"已经长大":"慢慢生长中");
   auto *water=btn("收露水",111,278,116,44,WorldWater);auto *sun=btn("晒太阳",239,278,116,44,WorldSun);wild_water_button=water;wild_sun_button=sun;
   lv_obj_add_event_cb(water,wild_garden_mark_cb,LV_EVENT_DRAW_MAIN_END,reinterpret_cast<void *>(static_cast<uintptr_t>(UiMark::Plant)));lv_obj_add_event_cb(sun,wild_garden_mark_cb,LV_EVENT_DRAW_MAIN_END,reinterpret_cast<void *>(static_cast<uintptr_t>(UiMark::Sun)));
   if(plot.water>=2||plot.water_wait_ms||ch_world::mature(plot))lv_obj_add_state(water,LV_STATE_DISABLED);
   if(plot.sun>=1||plot.sun_wait_ms||ch_world::mature(plot))lv_obj_add_state(sun,LV_STATE_DISABLED);
  }
 }else if(next==Page::WorldPersonality){
  char title_text[80];std::snprintf(title_text,sizeof(title_text),"有一点%s",ch_world::personality_name(wild_model.personality()));label(lv_screen_active(),title_text,111,115,244,GREEN);
  const char *names[]={"好奇","慢悠悠","黏人"};for(int i=0;i<3;++i){label(lv_screen_active(),names[i],108,164+i*48,100);char text[40];std::snprintf(text,sizeof(text),"%u",static_cast<unsigned>(wild_model.state.traits[i]));label(lv_screen_active(),text,281,164+i*48,72);auto *bar=lv_bar_create(lv_screen_active());lv_obj_set_pos(bar,133,191+i*48);lv_obj_set_size(bar,200,6);lv_bar_set_range(bar,0,100);lv_bar_set_value(bar,std::min(100,static_cast<int>(wild_model.state.traits[i])),LV_ANIM_OFF);}
 }else if(next==Page::WorldNeighbors){
  for(int i=0;i<3;++i){const int y=111+i*72;auto *card=box(lv_screen_active(),105,y,256,64,SOFT,12);auto *art=wild_image(card);wild_art(art,ch_world_art::sprite(static_cast<ch_world_art::Sprite>(i*2)),12,16);label(card,ch_world::neighbor_name(static_cast<ch_world::Neighbor>(i)),51,8,190);char text[80];std::snprintf(text,sizeof(text),"问候 %u 次 · %s",static_cast<unsigned>(wild_model.state.neighbor_visits[i]),wild_model.state.neighbor_visits[i]>=3?"熟悉的朋友":"慢慢认识中");label(card,text,51,33,190);}
 }else if(next==Page::WorldSkins){
  wild_pending_skin=wild_model.state.skin;wild_preview_skin=-1;lv_obj_set_y(wild_note,91);
  wild_preview=wild_image(lv_screen_active());
  for(int i=0;i<4;++i)wild_cards[i]=btn("",105+(i%2)*134,247+(i/2)*54,122,47,WorldSkinBase+i,i==wild_pending_skin?GREEN:SOFT);
  wild_skin_apply=btn("",160,357,146,34,WorldSkinApply,GREEN);

 }
 wild_footer();wild_refresh();
}
bool wild_command(int cmd){
 if(cmd<WorldHub||cmd>WorldSkinBase+3){
  if(cmd==Pet&&wild_model.event().kind==ch_world::Activity::Hide){const auto before=wild_model;if(wild_model.find_hide(now_ms())&&wild_commit(before)){animate(ch::Pose::Happy);say("找到啦！又被你发现了");}return true;}
  if(cmd==Pet||cmd==Sleep||cmd==Wash||cmd==Feed||cmd==Game||cmd==Treat||(cmd>=MotionBase&&cmd<MotionBase+15))wild_cancel();
  return false;
 }
 if(cmd==WorldHub){open(Page::WorldHub);return true;}
 if(!wild_storage_ok){say(wild_storage_message());return true;}
 if(cmd==WorldMap||cmd==WorldGarden||cmd==WorldPersonality||cmd==WorldNeighbors||cmd==WorldSkins){
  const Page next=cmd==WorldMap?Page::WorldMap:cmd==WorldGarden?Page::WorldGarden:cmd==WorldPersonality?Page::WorldPersonality:cmd==WorldNeighbors?Page::WorldNeighbors:Page::WorldSkins;open(next);return true;
 }
 if(cmd==WorldHide){
  if(const auto *reason=wild_activity_reason(now_ms())){say(reason);return true;}
  open(Page::Home);wild_cancel();const auto before=wild_model;
  if(!wild_model.start_hide(now_ms(),wild_context())){say("现在还不能藏起来，稍后再试");return true;}
  if(wild_commit(before)){model.life_interaction(now_ms());living.has_action=false;manual_until=0;draw_pet(now_ms());say("它藏起来啦，找找眨眼的小家伙");}
  return true;
 }
 if(cmd>=WorldTravelBase&&cmd<WorldTravelBase+6){
  if(const auto *reason=wild_activity_reason(now_ms())){say(reason);return true;}
  const auto target=ch_world::biome_scene(cmd-WorldTravelBase,ch::is_night_scene(rendered_scene));
  if(!ch_scene_background(static_cast<unsigned>(target))){say("场景暂时无法加载");return true;}
  wild_cancel();const auto before=wild_model;
  if(!wild_model.start_travel(rendered_scene,target,now_ms())){say("先走相通的小路，留下新的脚印");return true;}
  if(wild_commit(before)){wild_travel_switched=false;wild_travel_auto=model.state.auto_world;manual_until=0;model.reset_life(now_ms());living=ch::Life{};open(Page::Home);say("沿着落叶小路出发啦");}
  return true;
 }
 const auto before=wild_model;bool changed=false;const char *message="";
 if(cmd==WorldClue){changed=wild_model.claim_clue(now_ms());message="顺着眼神找到一颗小种子";}
 else if(cmd==WorldGreet){const auto who=wild_model.event().neighbor;changed=wild_model.greet_neighbor(now_ms());message=who==0?"慢慢蜗牛记住了你的问候":who==1?"枝头小鸟向你挥了挥翅膀":"萤火虫闪了闪，和你打招呼";}
 else if(cmd>=WorldPlantBase+1&&cmd<=WorldPlantBase+3){changed=wild_model.plant(rendered_scene,static_cast<ch_world::Plant>(cmd-WorldPlantBase));message="卷尾护着种子，轻轻种进森林";}
 else if(cmd==WorldWater){changed=wild_model.water(rendered_scene);message="接住一滴露水，浇给小植物";}
 else if(cmd==WorldSun){changed=wild_model.bask(rendered_scene);message="拨开叶子，让小植物晒晒太阳";}
 else if(cmd>=WorldSkinBase&&cmd<=WorldSkinBase+3){
  wild_pending_skin=cmd-WorldSkinBase;wild_message_until=0;wild_refresh();return true;
 }
 else if(cmd==WorldSkinApply){
  if(model.stage()!=ch::GrowthStage::Adult){say("花纹先收集，成年后再换上");return true;}
  const auto skin=static_cast<ch_world::Skin>(wild_pending_skin);
  if(!wild_model.skin_available(skin)){say("继续探索、看夜景和种植物来收集");return true;}
  changed=wild_model.select_skin(skin,model.stage());message="换上了属于它的森林花纹";
 }

 if(changed&&wild_commit(before)){
  if(cmd==WorldClue||cmd==WorldGreet){animate(ch::Pose::Wave,1200);draw_pet(now_ms());}
  else if(page==Page::WorldGarden||page==Page::WorldSkins)open(page);
  say(message);
 }else if(!changed&&(cmd>=WorldPlantBase+1&&cmd<=WorldPlantBase+3))say("种子不够了，沿小路探索或寻找线索吧");
 return true;
}
void wild_tick(uint32_t elapsed,uint64_t now){
 if(!wild_storage_ok)return;
 const auto previous=wild_model.event();auto context=wild_context();
 if(context.eligible)wild_visit();
 if(!wild_storage_ok)return;
 const bool wet=context.weather==ch::Weather::Rain||context.weather==ch::Weather::Storm;
 if(wet&&previous.kind!=ch_world::Activity::None&&previous.kind!=ch_world::Activity::Travel&&previous.kind!=ch_world::Activity::Hide)wild_cancel();
 // Apply a due arrival before tick expires the transient route. A delayed UI
 // frame may cross both the midpoint and endpoint in one call.
 if(previous.kind==ch_world::Activity::Travel&&context.eligible&&!wild_travel_switched&&now>=previous.start&&now-previous.start>=previous.duration/2){
  if(ch_scene_background(static_cast<unsigned>(previous.target_scene))){
   model.select_scene(previous.target_scene);if(wild_travel_auto)model.set_world_auto(true);save(true);wild_travel_switched=true;
   rendered_scene=ch::effective_scene(model.state,hw.time_valid?hw.hour:-1);lv_image_set_src(background,ch_scene_background(static_cast<unsigned>(rendered_scene)));lv_obj_invalidate(background);wild_visit();if(!wild_storage_ok)return;context.scene=rendered_scene;
  }else{wild_cancel();say("这条小路暂时走不通，稍后再试");}
 }
 wild_model.tick(elapsed,now,context);const auto &event=wild_model.event();
 if(previous.kind!=ch_world::Activity::None&&event.kind==ch_world::Activity::None){
  if(previous.kind==ch_world::Activity::Travel){model.reset_life(now);living=ch::Life{};if(wild_travel_switched)say("到了新的栖息地，留下小脚印");wild_travel_switched=false;}
  else if(previous.kind==ch_world::Activity::Hide)say("它眨眨眼，自己露出来啦");
 }
 if(previous.kind==ch_world::Activity::None&&event.kind!=ch_world::Activity::None){
  model.life_interaction(now);living.has_action=false;
  if(event.kind==ch_world::Activity::Clue)say("咦？顺着它的眼神找找树叶");
  else if(event.kind==ch_world::Activity::Neighbor){char text[80];std::snprintf(text,sizeof(text),"%s来啦，点它打个招呼",ch_world::neighbor_name(static_cast<ch_world::Neighbor>(event.neighbor)));say(text);}
  else if(event.kind==ch_world::Activity::LeafFace)say("风吹来一片叶子，盖住小脸啦");
  else if(event.kind==ch_world::Activity::StickyLeaf)say("哎呀，舌头粘到落叶了");
  else if(event.kind==ch_world::Activity::TailChase)say("绕两步，看看自己的卷尾巴");
 }
 model.set_life_style(wild_model.life_style());
}
bool wild_actor_pose(ch::Pose &pose,uint64_t &start,uint32_t &duration,bool &finite,uint64_t now){
 const auto &event=wild_model.event();if(!wild_storage_ok||!wild_model.active()||page!=Page::Home)return false;
 start=event.start;duration=event.duration;finite=true;
 switch(event.kind){
  case ch_world::Activity::Travel:case ch_world::Activity::TailChase:pose=ch::Pose::Walk;break;
  case ch_world::Activity::Hide:{const auto phase=(now-event.start)%2600;pose=phase>=2150?ch::Pose::Blink:ch::Pose::Idle;finite=pose==ch::Pose::Blink;if(finite){start=now-phase+2150;duration=450;}break;}
  case ch_world::Activity::Clue:pose=ch::Pose::Stretch;break;
  case ch_world::Activity::Neighbor:pose=ch::Pose::Wave;break;
  case ch_world::Activity::LeafFace:pose=ch::Pose::Dizzy;break;
  case ch_world::Activity::StickyLeaf:pose=ch::Pose::Eat;break;
  default:return false;
 }
 return true;
}
float wild_offset(float original,int size,uint64_t now){
 const auto &event=wild_model.event();const float limit=(302-size)*.5f;
 if(event.kind==ch_world::Activity::Travel){const float p=std::clamp(static_cast<float>(now-event.start)/event.duration,0.f,1.f);return p<.5f?limit*p*2:-limit*(1-p)*2;}
 if(event.kind==ch_world::Activity::TailChase)return std::clamp(original+static_cast<float>(std::sin((now-event.start)*.0048)*16),-limit,limit);
 return original;
}
ch_mood::Tone wild_tone(ch_mood::Tone base){
 if(page==Page::Home&&wild_model.event().kind==ch_world::Activity::Hide){
  if(ch::is_night_scene(rendered_scene))return ch_mood::Tone::CamouflageMoon;
  return ch::is_branch(rendered_scene)?ch_mood::Tone::CamouflageBark:ch_mood::Tone::CamouflageMoss;
 }
 return base;
}
void wild_overlay(uint64_t now,int x,int y,int size,const ch_animation_t &animation,int index){
 const bool home=page==Page::Home,available=home&&wild_storage_ok&&!screen_dimmed&&!alarm.ringing();const auto &event=wild_model.event();
 for(auto *object:{wild_token,wild_gaze,wild_neighbor,wild_neighbor_hit,wild_clue,wild_wipe,wild_dream})wild_visible(object,false);
 const int group=ch_world::biome(rendered_scene);
 if(available&&group>=0&&wild_model.state.plots[group].kind){const auto &plot=wild_model.state.plots[group];wild_art(wild_plant,ch_world_art::plant(plot.kind-1,ch_world::plant_stage(plot)),332,ch::scene_baseline(rendered_scene)-28);const lv_opa_t opacity=ch::is_night_scene(rendered_scene)?170:255;if(lv_obj_get_style_opa(wild_plant,LV_PART_MAIN)!=opacity)lv_obj_set_style_opa(wild_plant,opacity,0);}else wild_visible(wild_plant,false);
 const bool unobstructed=available&&wild_activity_reason(now)==nullptr&&!model.needs()&&!wild_model.active()&&active_encounter<0&&(!toast_obj||!lv_obj_is_visible(toast_obj)||now>=toast_until)&&!(forest_storage_ok&&forest.date_ready()&&forest.active_wish()>=0);
 wild_gate_state(unobstructed);
 if(!available)return;
 if(now<wild_seed_until&&(!wild_model.active()||event.kind==ch_world::Activity::Travel)&&!model.state.sleeping&&!model.feeding()){
  const float tail=current_facing_left?.79f:.21f;wild_art(wild_token,ch_world_art::sprite(ch_world_art::Sprite::Seed),x+static_cast<int>(size*tail)-8,y+static_cast<int>(size*.78f)-8,256);
 }
 if(event.kind==ch_world::Activity::Travel){const uint64_t t=now>=event.start?now-event.start:0;const auto distance=static_cast<int64_t>(t)-event.duration/2;const int opacity=std::max(0,210-static_cast<int>(std::abs(distance))*2);if(opacity){lv_obj_set_style_bg_opa(wild_wipe,opacity,0);wild_visible(wild_wipe,true);}}
 if(event.kind==ch_world::Activity::Clue){
  wild_visible(wild_clue,true);lv_obj_move_foreground(wild_clue);static lv_point_precise_t points[2];points[0]={static_cast<lv_value_precise_t>(x+size*.85f),static_cast<lv_value_precise_t>(y+size*.51f)};points[1]={344,151};lv_line_set_points(wild_gaze,points,2);wild_visible(wild_gaze,(now/350)%2==0);
 }
 if(event.kind==ch_world::Activity::Neighbor){
  const auto kind=static_cast<ch_world_art::Sprite>(event.neighbor*2+(now/350)%2);const int nx=112+static_cast<int>(std::min<uint64_t>(220,(now-event.start)/28));const int ny=ch::scene_baseline(rendered_scene)-28-(event.neighbor?20:0);
  wild_art(wild_neighbor,ch_world_art::sprite(kind),nx,ny);lv_obj_set_pos(wild_neighbor_hit,nx-16,ny-6);wild_visible(wild_neighbor_hit,true);lv_obj_move_foreground(wild_neighbor_hit);
 }
 if(event.kind==ch_world::Activity::LeafFace){wild_art(wild_token,ch_world_art::sprite((now/350)%2?ch_world_art::Sprite::Leaf0:ch_world_art::Sprite::Leaf1),x+static_cast<int>(size*.78)-16,y+static_cast<int>(size*.52)-16);}
 if(event.kind==ch_world::Activity::StickyLeaf){
  const float mx=animation.mouth_x[index],my=animation.mouth_y[index];if(mx>=0&&my>=0){const float extension=24+static_cast<float>(std::sin((now-event.start)*.006)*8);const int px=static_cast<int>(std::lround(x+size*mx)),py=static_cast<int>(std::lround(y+size*my));static lv_point_precise_t points[2];points[0]={static_cast<lv_value_precise_t>(px),static_cast<lv_value_precise_t>(py)};points[1]={static_cast<lv_value_precise_t>(px+extension),static_cast<lv_value_precise_t>(py-8)};lv_line_set_points(tongue,points,2);wild_visible(tongue,true);wild_art(wild_token,ch_world_art::sprite(ch_world_art::Sprite::Leaf0),px+static_cast<int>(extension)-8,py-17,256);}
 }
 if(model.state.sleeping&&(now/1000)%22<7){
  const int kind=wild_model.state.dream,item=kind==static_cast<int>(ch_world::Dream::Food)?wild_model.state.last_food:kind==static_cast<int>(ch_world::Dream::Game)?wild_model.state.last_game:0;
  if(kind!=wild_dream_kind||item!=wild_dream_item){
   lv_obj_clean(wild_dream_content);
   if(kind==0)insect_shape(wild_dream_content,static_cast<ch::Item>(item));
   else if(kind==1&&item==0)insect_shape(wild_dream_content,ch::Item::Fly);
   else if(kind==1&&item==1){auto *art=wild_image(wild_dream_content);wild_art(art,ch_world_art::sprite(ch_world_art::Sprite::Leaf0),0,0);}
   else if(kind==1)icon(wild_dream_content,item==2?3:10,5,4,3);
   else{auto *art=wild_image(wild_dream_content);wild_art(art,ch_world_art::sprite(ch_world_art::Sprite::FlowerBloom),0,0);}
   wild_dream_kind=kind;wild_dream_item=item;
  }
  lv_obj_set_pos(wild_dream,std::clamp(x+12,102,302),std::max(128,y+static_cast<int>(size*.37)-48));wild_visible(wild_dream,true);
 }
}
