// Small code-drawn UI marks. No new bitmap, animation timer or pet-frame copy.
enum class UiMark { Heart,Food,Energy,Mood,Map,Eye,Plant,Bird,Pattern,Sun,Cloud,Rain,Check,Wait,Lock,Info,Battery };
const char *ui_mark_pattern(UiMark mark){
 static const char *patterns[]={
  "0110110/1111111/1111111/0111110/0011100/0001000/0000000",
  "0000000/0011100/0111110/1111111/0111110/1111111/0000000",
  "0001100/0011000/0110000/1111111/0001100/0011000/0110000",
  "0111110/1100011/1010101/1000001/1011101/1100011/0111110",
  "1110111/1011101/1010101/1010101/1010101/1110111/0000000",
  "0000000/0011100/0111110/1101011/0111110/0011100/0000000",
  "0001000/1101011/0111110/0001000/0001000/0111110/0111110",
  "0001100/0011110/0111011/1111110/0111100/0010100/0110110",
  "0011100/0111110/1101011/1111111/1101011/0111110/0011100",
  "1001001/0101010/0011100/1111111/0011100/0101010/1001001",
  "0000000/0011100/0111110/1111111/1111111/0000000/0000000",
  "0011100/0111110/1111111/1111111/0000000/0101010/1010100",
  "0000001/0000011/0100110/1111100/0111000/0010000/0000000",
  "1111111/0100010/0010100/0001000/0010100/0111110/1111111",
  "0011100/0100010/0100010/1111111/1110111/1110111/1111111",
  "0011100/0100010/1001001/1000001/1001001/0100010/0011100",
  "0001000/0111110/0100010/0100010/0100010/0100010/0111110"
 };
 return patterns[static_cast<unsigned>(mark)];
}
void ui_rect(lv_layer_t *layer,int x,int y,int w,int h,lv_color_t color,lv_opa_t opacity=255){
 if(w<=0||h<=0||!opacity)return;
 lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_color=color;d.bg_opa=opacity;d.radius=0;
 lv_area_t area{x,y,x+w-1,y+h-1};lv_draw_rect(layer,&d,&area);
}
void ui_mark_draw(lv_layer_t *layer,UiMark mark,int x,int y,int scale,lv_color_t color,bool outline=false){
 const char *pattern=ui_mark_pattern(mark);
 if(outline){int row=0,col=0;for(const char *p=pattern;*p;++p){if(*p=='/'){++row;col=0;continue;}if(*p=='1')ui_rect(layer,x+col*scale-1,y+row*scale-1,scale+2,scale+2,lv_color_hex(INK));++col;}}
 int row=0,col=0;for(const char *p=pattern;*p;++p){if(*p=='/'){++row;col=0;continue;}if(*p=='1')ui_rect(layer,x+col*scale,y+row*scale,scale,scale,color);++col;}
}
void ui_mark_cb(lv_event_t *event){
 auto *object=static_cast<lv_obj_t *>(lv_event_get_current_target(event));lv_area_t area;lv_obj_get_coords(object,&area);
 const auto packed=reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
 const auto mark=static_cast<UiMark>(packed&255);const int scale=static_cast<int>((packed>>8)&15);
 ui_mark_draw(lv_event_get_layer(event),mark,area.x1+1,area.y1+1,scale,lv_obj_get_style_bg_color(object,LV_PART_MAIN),packed&0x1000);
}
lv_obj_t *ui_mark(lv_obj_t *parent,UiMark kind,int x,int y,int scale,uint32_t color,bool outline=false){
 auto *object=box(parent,x,y,scale*7+2,scale*7+2,color,0,0);
 const uintptr_t packed=static_cast<unsigned>(kind)|(scale<<8)|(outline?0x1000:0);
 lv_obj_add_event_cb(object,ui_mark_cb,LV_EVENT_DRAW_MAIN_END,reinterpret_cast<void *>(packed));return object;
}
void ui_step_fill(lv_layer_t *layer,const lv_area_t &a,lv_color_t color,lv_opa_t opacity){
 const int w=lv_area_get_width(&a),h=lv_area_get_height(&a);
 ui_rect(layer,a.x1+4,a.y1,w-8,2,color,opacity);ui_rect(layer,a.x1+2,a.y1+2,w-4,2,color,opacity);
 ui_rect(layer,a.x1,a.y1+4,w,h-8,color,opacity);
 ui_rect(layer,a.x1+2,a.y2-3,w-4,2,color,opacity);ui_rect(layer,a.x1+4,a.y2-1,w-8,2,color,opacity);
}
void ui_pixel_button_cb(lv_event_t *event){
 const auto code=lv_event_get_code(event);
 if(code==LV_EVENT_COVER_CHECK){lv_event_set_cover_res(event,LV_COVER_RES_NOT_COVER);lv_event_stop_processing(event);return;}
 if(code!=LV_EVENT_DRAW_MAIN)return;
 auto *object=static_cast<lv_obj_t *>(lv_event_get_current_target(event));
 const auto opacity=lv_obj_get_style_bg_opa(object,LV_PART_MAIN);
 // Transparent game targets retain their original transparent hit regions.
 if(opacity){
  auto *layer=lv_event_get_layer(event);lv_area_t area;lv_obj_get_coords(object,&area);
  const auto fill=lv_obj_get_style_bg_color(object,LV_PART_MAIN);
  const auto edge=lv_obj_has_state(object,LV_STATE_DISABLED)?lv_color_hex(0x89977a):lv_color_hex(INK);
  ui_step_fill(layer,area,edge,opacity);lv_area_t inner{area.x1+2,area.y1+2,area.x2-2,area.y2-2};ui_step_fill(layer,inner,fill,opacity);
  if(!lv_obj_has_state(object,LV_STATE_DISABLED))ui_rect(layer,area.x1+7,area.y1+3,lv_area_get_width(&area)-14,1,lv_color_mix(lv_color_white(),fill,100),opacity);
 }
 lv_event_stop_processing(event);
}
void ui_button_state_cb(lv_event_t *event){
 auto *object=static_cast<lv_obj_t *>(lv_event_get_current_target(event));
 const auto previous=*static_cast<lv_state_t *>(lv_event_get_param(event));
 if(!((previous^lv_obj_get_state(object))&LV_STATE_DISABLED)||!lv_obj_get_child_count(object))return;
 auto *caption=lv_obj_get_child(object,0);if(!lv_obj_check_type(caption,&lv_label_class))return;
 if(lv_obj_has_state(object,LV_STATE_DISABLED))lv_obj_add_state(caption,LV_STATE_DISABLED);else lv_obj_remove_state(caption,LV_STATE_DISABLED);
}
UiMark ui_feedback_mark(const char *text){
 if(std::strstr(text,"待确认")||std::strstr(text,"不可用")||std::strstr(text,"失败")||std::strstr(text,"不够")||std::strstr(text,"没有"))return UiMark::Lock;
 if(std::strstr(text,"等待")||std::strstr(text,"先")||std::strstr(text,"还需")||std::strstr(text,"冷却"))return UiMark::Wait;
 if(std::strstr(text,"完成")||std::strstr(text,"已保存")||std::strstr(text,"已领取")||std::strstr(text,"已结算")||std::strstr(text,"已经很干净")||std::strstr(text,"捉到")||std::strstr(text,"接住")||std::strstr(text,"换上")||std::strstr(text,"种进"))return UiMark::Check;
 return UiMark::Info;
}
void ui_feedback_cb(lv_event_t *event){
 if(lv_event_get_code(event)==LV_EVENT_REFR_EXT_DRAW_SIZE){auto *extra=static_cast<int32_t *>(lv_event_get_param(event));*extra=std::max<int32_t>(*extra,18);return;}
 if(lv_event_get_code(event)!=LV_EVENT_DRAW_MAIN_END)return;
 auto *object=static_cast<lv_obj_t *>(lv_event_get_current_target(event));const char *text=lv_label_get_text(object);if(!text||!*text)return;
 lv_area_t area;lv_obj_get_coords(object,&area);const bool bubble=lv_event_get_user_data(event)!=nullptr;
 ui_mark_draw(lv_event_get_layer(event),ui_feedback_mark(text),bubble?area.x1+5:area.x1-17,area.y1+6,2,lv_color_hex(INK));
}
void ui_feedback(lv_obj_t *object,bool bubble=false){lv_obj_add_event_cb(object,ui_feedback_cb,LV_EVENT_ALL,bubble?reinterpret_cast<void *>(1):nullptr);lv_obj_refresh_ext_draw_size(object);}
