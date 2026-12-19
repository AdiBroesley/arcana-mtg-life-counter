#include "assets/Fonts.hpp"
#include "AppUI.hpp"
#include "platform/IProfiler.hpp"
#include "Widgets/DialWidgets.hpp"
#include "Widgets/ToolIcons.hpp"
// LVGL 9.2 keeps its custom hit-test payload in this pinned-version header.
#include "src/core/lv_obj_event_private.h"
#include <algorithm>
#include <cmath>
#include <chrono>
namespace mtg {
using namespace widgets;
namespace {
// Match the interactive region to the circular mask, including partially cut buttons.
void circularClipHit(lv_event_t* event) {
 auto* hit=static_cast<lv_hit_test_info_t*>(lv_event_get_param(event));
 auto* obj=static_cast<lv_obj_t*>(lv_event_get_target(event));
 for(auto* parent=obj;parent;parent=lv_obj_get_parent(parent)) {
  if(!lv_obj_get_style_clip_corner(parent,0))continue;
  lv_area_t area;lv_obj_get_coords(parent,&area);
  auto diameter=std::min(lv_area_get_width(&area),lv_area_get_height(&area));
  if(lv_obj_get_style_radius(parent,0)<diameter/2)continue;
  std::int64_t dx=2*hit->point->x-area.x1-area.x2,dy=2*hit->point->y-area.y1-area.y2;
  if(dx*dx+dy*dy>static_cast<std::int64_t>(diameter)*diameter){hit->res=false;return;}
 }
}
lv_obj_t* heart(lv_obj_t* parent,int x,int y) {
 // One antialiased outline avoids seams between separately rotated shapes.
 return label(parent,"\xef\x80\x84",x,y,36,&heart_symbol,0xff2449);
}
lv_obj_t* arc(lv_obj_t* parent,int size,int y,unsigned from,unsigned to,unsigned color,int width) {
 auto* a=lv_arc_create(parent);lv_obj_set_size(a,size,size);lv_obj_set_pos(a,(360-size)/2,y);
 lv_obj_set_style_bg_opa(a,0,LV_PART_KNOB);lv_obj_set_style_arc_opa(a,0,LV_PART_INDICATOR);
 lv_obj_set_style_arc_width(a,width,LV_PART_MAIN);lv_obj_set_style_arc_color(a,lv_color_hex(color),LV_PART_MAIN);
 lv_obj_set_style_arc_rounded(a,false,LV_PART_MAIN);lv_arc_set_bg_angles(a,from,to);
 lv_obj_remove_flag(a,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_pad_all(a,0,0);return a;
}
void lifeSegments(lv_obj_t* screen) {
 // Anchor actual segment starts at 270 degrees (top) and 90 degrees (bottom).
 lv_obj_t* halves[2];
 for(unsigned side=0;side<2;++side){halves[side]=box(screen,72+108*side,82,108,216);lv_obj_set_style_bg_opa(halves[side],0,0);lv_obj_set_style_radius(halves[side],0,0);lv_obj_set_style_clip_corner(halves[side],true,0);lv_obj_remove_flag(halves[side],LV_OBJ_FLAG_CLICKABLE);}
 for(unsigned i=0;i<16;++i) {
  unsigned from=(270+static_cast<unsigned>(std::round(i*22.5)))%360,to=from+17;
  unsigned side=(from<90 || from>=270)?1:0;
  auto* segment=arc(halves[side],216,0,from,to,side?teal:red,4);lv_obj_set_x(segment,side?-108:0);
 }
}
constexpr unsigned duelColors[]{0x63e4df,0xc2a9ff};
constexpr int duelScoreY[]{253,107};
void faceNorth(lv_obj_t* obj) {
 lv_obj_set_style_transform_pivot_x(obj,lv_pct(50),0);
 lv_obj_set_style_transform_pivot_y(obj,lv_pct(50),0);
 lv_obj_set_style_transform_rotation(obj,1800,0);
}

}
void AppUI::dialFrame() {
 arc(screen_,348,6,0,360,violet,2);
 if(view_!=View::Home || selectedPlayer_!=1)arc(screen_,338,11,0,360,violet,1);
}
void AppUI::playerWedgeHit(lv_event_t* event) {
 auto* binding=static_cast<Binding*>(lv_event_get_user_data(event));auto& self=*binding->ui;
 auto* hit=static_cast<lv_hit_test_info_t*>(lv_event_get_param(event));lv_area_t area;lv_obj_get_coords(self.screen_,&area);
 double dx=hit->point->x-area.x1-180,dy=hit->point->y-area.y1-180,r2=dx*dx+dy*dy;
 unsigned first=self.networkFace()?2:self.game_.state().format==GameFormat::TwoHeadedGiant?3:2;auto count=self.networkFace()?static_cast<unsigned>(self.multiplayer_->opponents().size()):self.game_.state().playerCount-first+1;if(!count){hit->res=false;return;}
 double angle=std::atan2(dy,dx)*180/3.141592653589793;if(angle<0)angle+=360;
 double sweep=count>5?120.0:90.0;double start=270-sweep/2+(binding->arg-first)*sweep/count,end=start+sweep/count;
 hit->res=r2>=133.0*133.0 && r2<=164.0*164.0 && angle>=start && angle<=end;
}
void AppUI::playerTabs() {
 const unsigned colors[]{0xb62e51,0xb9a33e,0x23966b,0x497e9e,0x7d4ba1,0xba7146,0x359b9e,0xb34d83,0x72943b,0x6079bc,0x9b6949,0x8c57a4};
 unsigned first=networkFace()?2:game_.state().format==GameFormat::TwoHeadedGiant?3:2;auto count=networkFace()?static_cast<unsigned>(multiplayer_->opponents().size()):game_.state().playerCount-first+1;if(count==0)return;const double sweep=count>5?120.0:90.0,span=sweep/count;
 for(unsigned i=first-1;i<first-1+count;++i) {
  double start=270-sweep/2+(i-(first-1))*span,middle=start+span/2,angle=middle*3.141592653589793/180.0;
  auto from=static_cast<unsigned>(start+1),to=static_cast<unsigned>(start+span-1);
  arc(screen_,326,17,from,to,networkFace()&&multiplayer_->opponents()[i-1].id.empty()?0x243640:colors[i],29);
  if(selectedPlayer_==i+1) {
   arc(screen_,326,17,from,to,violet,1);arc(screen_,270,45,from,to,violet,1);
   for(double edge:{start+1,start+span-1}) {
    double theta=edge*3.141592653589793/180.0;
    tabEdgePoints_.push_back({lv_point_precise_t{static_cast<int>(std::round(180+134*std::cos(theta))),static_cast<int>(std::round(180+134*std::sin(theta)))},lv_point_precise_t{static_cast<int>(std::round(180+163*std::cos(theta))),static_cast<int>(std::round(180+163*std::sin(theta)))}});
    auto* line=lv_line_create(screen_);lv_line_set_points(line,tabEdgePoints_.back().data(),2);lv_obj_set_style_line_width(line,1,0);lv_obj_set_style_line_color(line,lv_color_hex(violet),0);lv_obj_remove_flag(line,LV_OBJ_FLAG_CLICKABLE);
   }
  }
  // The transparent target covers the complete annular sector, not just its text.
  auto* b=button(screen_,"",17,17,326,326,SelectPlayer,i+1);auto* binding=&bindings_.back();
  lv_obj_set_style_pad_all(b,0,0);lv_obj_set_style_bg_opa(b,0,0);lv_obj_set_style_bg_opa(b,0,LV_STATE_PRESSED);lv_obj_set_style_border_width(b,0,0);lv_obj_set_style_radius(b,0,0);lv_obj_clean(b);
  lv_obj_add_flag(b,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(b,playerWedgeHit,LV_EVENT_HIT_TEST,binding);
  const auto* font=count>3?&tab_font:&lv_font_montserrat_14;int w=count>5?static_cast<int>(148*span*3.141592653589793/180)-2:count>3?48:62,h=font->line_height*2;
  int x=static_cast<int>(std::round(180+148*std::cos(angle))),y=static_cast<int>(std::round(180+148*std::sin(angle)));
  auto* caption=box(b,x-17-w/2,y-17-h/2,w,h);lv_obj_set_style_bg_opa(caption,0,0);lv_obj_set_style_radius(caption,0,0);lv_obj_remove_flag(caption,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_transform_pivot_x(caption,w/2,0);lv_obj_set_style_transform_pivot_y(caption,h/2,0);
  int rotation=static_cast<int>(std::round((middle-270)*10));lv_obj_set_style_transform_rotation(caption,(rotation+3600)%3600,0);
  auto* playerName=label(caption,networkFace()?multiplayer_->opponents()[i-1].name:"P"+std::to_string(i+1),0,0,w,font);
  if(networkFace())lv_label_set_long_mode(playerName,LV_LABEL_LONG_DOT);
  tabValues_[i]=label(caption,"",0,font->line_height,w,font);
 }
}
void AppUI::buildLifecycle() {
 if(view_==View::Startup) {
  label(screen_,"A R C A N A",65,67,230,&lv_font_montserrat_20,violet);
  label(screen_,"LIFE COUNTER",55,103,250,&lv_font_montserrat_14,muted);
  newGameButton_=button(screen_,"New Game",83,145,194,44,NewGame);
  updateButton_=button(screen_,"Update",83,202,194,40,OpenUpdates);
  button(screen_,"About",103,255,154,36,OpenAbout);
  detail_=label(screen_,"",70,304,220,&lv_font_montserrat_14,muted);
 }else if(view_==View::FormatSelect) {
  const unsigned colors[]{0x7c58ba,0x468ca9,0x349353,0xb18038,0x607eb1};
  const ToolIcon icons[]{ToolIcon::Shield,ToolIcon::D20,ToolIcon::LifeLink,ToolIcon::Reset,ToolIcon::Coin};
  for(unsigned i=0;i<5;++i)radialSector(formatName(static_cast<GameFormat>(i)),i,5,ChooseFormat,i,colors[i],icons[i]);
  radialBack();
 }else if(view_==View::PlayerSetup) {
  auto* top=radialSector("",0,4,NoAction,0,0x246e88,ToolIcon::D20);lv_obj_clean(top);
  label(screen_,formatName(draftFormat_),105,47,150,&lv_font_montserrat_14,ink);
  value_=label(screen_,"",101,81,158,&lv_font_montserrat_20,ink);
  hint_=label(screen_,"",93,112,174,&tab_font,ink);
  bool adjustable=draftFormat_==GameFormat::Commander||draftFormat_==GameFormat::Classic||draftFormat_==GameFormat::TwoHeadedGiant;
  radialSector(adjustable?"Add":"Fixed",1,4,adjustable?Plus:NoAction,0,adjustable?teal:0x30504b,adjustable?ToolIcon::Plus:ToolIcon::LifeLink);
  radialSector("Confirm",2,4,ConfirmPlayers,0,0x7c58ba,ToolIcon::Confirm);
  radialSector(adjustable?"Remove":"Fixed",3,4,adjustable?Minus:NoAction,0,adjustable?red:0x50303d,adjustable?ToolIcon::Minus:ToolIcon::LifeLink);
  radialBack();

 }
}
void AppUI::refreshLifecycle() {
 if(view_==View::Startup){
  if(updateStatus_.phase==UpdatePhase::Available)lv_obj_remove_state(updateButton_,LV_STATE_DISABLED);else lv_obj_add_state(updateButton_,LV_STATE_DISABLED);
  text(detail_,updateStatus_.phase==UpdatePhase::Available?"Version "+updateStatus_.latest+" available":updateStatus_.busy()?"Checking for updates...":updateStatus_.phase==UpdatePhase::Current?"Up to date":"Wi-Fi & updates in About");
 }

 if(view_==View::PlayerSetup){text(value_,draftFormat_==GameFormat::TwoHeadedGiant?std::to_string(draftPlayers_/2)+" Teams / "+std::to_string(draftPlayers_)+"P":std::to_string(draftPlayers_)+"-Players");if(hint_)text(hint_,notice_);}
}
void AppUI::buildDial() {
 if(duelDial()){buildDuelDial();return;}
 if(idleLifeView_){buildIdleDial();return;}
 if(selectedPlayer_==1&&redesignedFace(displayFaceDesign())){buildFaceLayout();return;}
 if(selectedPlayer_==1)playerTabs();
 if(selectedPlayer_==1) {
  counterRockers();
  auto* rim=box(screen_,68,78,224,224,background);lv_obj_set_style_radius(rim,LV_RADIUS_CIRCLE,0);lv_obj_set_style_clip_corner(rim,true,0);
  lv_obj_add_flag(rim,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(rim,circularClipHit,LV_EVENT_HIT_TEST,nullptr);
  auto* lifeCircle=box(rim,4,4,216,216,background);
  lv_obj_set_style_radius(lifeCircle,LV_RADIUS_CIRCLE,0);lv_obj_set_style_clip_corner(lifeCircle,true,0);
  lv_obj_add_flag(lifeCircle,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(lifeCircle,circularClipHit,LV_EVENT_HIT_TEST,nullptr);
  for(unsigned side=0;side<2;++side){
   auto* half=box(lifeCircle,108*side,0,108,216,side?0x09281f:0x29131f);lv_obj_set_style_radius(half,0,0);
   lv_obj_add_flag(half,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(half,circularClipHit,LV_EVENT_HIT_TEST,nullptr);
   bindings_.push_back({this,side?Plus:Minus,side});lv_obj_add_event_cb(half,lifeTouch,LV_EVENT_ALL,&bindings_.back());
  }
  auto* upper=box(screen_,180,82,1,108,teal);lv_obj_remove_flag(upper,LV_OBJ_FLAG_CLICKABLE);
  auto* lower=box(screen_,180,190,1,108,red);lv_obj_remove_flag(lower,LV_OBJ_FLAG_CLICKABLE);
  battery_=box(screen_,166,235,28,14,background);lv_obj_set_style_bg_opa(battery_,0,0);lv_obj_remove_flag(battery_,LV_OBJ_FLAG_CLICKABLE);
  value_=label(screen_,"4",94,161,68,&life_digits,ink);
  lifeRight_=label(screen_,"0",198,161,68,&life_digits,ink);
  lifeSegments(screen_);
  arc(screen_,224,78,0,360,violet,2);
  lifeMarker_=heart(screen_,162,120);
  if(networkFace()){
   const auto& name=profile_->name();const auto* font=lv_text_get_width(name.c_str(),static_cast<uint32_t>(name.size()),&lv_font_montserrat_14,0)>128?&tab_font:&lv_font_montserrat_14;
   label(screen_,name,92,104,176,font,ink);
  }
  status_=label(screen_,"",95,260,170,&lv_font_montserrat_14,teal);
  lv_label_set_long_mode(status_,LV_LABEL_LONG_WRAP);lv_obj_set_height(status_,34);
  partialDividers();
  counterShortcuts();
  auto* gear=button(screen_,LV_SYMBOL_SETTINGS,158,168,44,44,OpenGear);
  lv_obj_set_style_radius(gear,LV_RADIUS_CIRCLE,0);lv_obj_set_style_pad_all(gear,0,0);lv_obj_set_style_border_color(gear,lv_color_hex(violet),0);
  auto* glyph=lv_obj_get_child(gear,0);lv_obj_set_style_text_font(glyph,&lv_font_montserrat_32,0);
  lv_obj_set_width(glyph,LV_SIZE_CONTENT);lv_obj_set_height(glyph,LV_SIZE_CONTENT);lv_obj_center(glyph);
  // Keep the circular geometry, but clip its invalidation to the visible bottom
  // sector. State/style changes on a full-circle target otherwise repaint the face.
  auto* undoClip=box(screen_,17,290,326,60);
  lv_obj_set_style_bg_opa(undoClip,0,0);lv_obj_set_style_radius(undoClip,0,0);lv_obj_remove_flag(undoClip,LV_OBJ_FLAG_CLICKABLE);
  undoArc_=arc(undoClip,326,-273,60,120,0x303c43,29);lv_obj_set_x(undoArc_,0);
  undo_=button(undoClip,"Undo",0,-273,326,326,RecentUndo);
  // This is an invisible hit target, so remove the button theme (including its
  // delayed state animations) and restore only the required geometry/styles.
  lv_obj_remove_style_all(undo_);lv_obj_set_pos(undo_,0,-273);lv_obj_set_size(undo_,326,326);
  lv_obj_set_style_bg_opa(undo_,0,0);lv_obj_set_style_bg_opa(undo_,0,LV_STATE_PRESSED);lv_obj_set_style_bg_opa(undo_,0,LV_STATE_DISABLED);lv_obj_set_style_border_width(undo_,0,0);lv_obj_set_style_radius(undo_,0,0);lv_obj_set_style_pad_all(undo_,0,0);
  // Dim only the glyphs, rather than alpha-compositing this 326px touch target.
  lv_obj_set_style_opa(undo_,LV_OPA_COVER,LV_STATE_DISABLED);
  lv_obj_add_flag(undo_,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(undo_,undoSectorHit,LV_EVENT_HIT_TEST,this);
  auto* undoText=lv_obj_get_child(undo_,0);lv_obj_set_align(undoText,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(undoText,85,302);lv_obj_set_size(undoText,156,18);
  lv_obj_set_style_text_opa(undoText,0,0);
  if(displayFaceDesign())decorateFaceConcept();
 }else {
  if(networkFace()||!usesCommanderDamage(game_.state().format)) {
   bool open=networkFace()&&multiplayer_->opponents()[selectedPlayer_-2].id.empty();bool editable=!networkFace()||(open&&multiplayer_->hosting());
   auto* total=radialSector("",0,3,NoAction,0,open?0x243640:0x246e88,ToolIcon::LifeLink);lv_obj_clean(total);
   label(screen_,networkFace()?multiplayer_->opponents()[selectedPlayer_-2].name:"P"+std::to_string(selectedPlayer_)+" / LIFE",95,47,170,&lv_font_montserrat_14,ink);
   value_=label(screen_,"",112,77,136,&lv_font_montserrat_48,ink);if(open)label(screen_,"Open slot",120,121,120,&tab_font,muted);
   radialSector(editable?"Add 1":open?"Waiting":"Player life",1,3,editable?Plus:NoAction,0,teal,ToolIcon::Plus);radialSector(editable?"Remove 1":open?"Free slot":"Synced",2,3,editable?Minus:NoAction,0,red,ToolIcon::LifeLink);radialBack(CloseDial);return;
  }
  unsigned sectors=game_.state().format==GameFormat::TwoHeadedGiant?6:5;
  auto* total=radialSector("",0,sectors,NoAction,0,0x246e88,ToolIcon::D20);lv_obj_clean(total);
  label(screen_,"P"+std::to_string(selectedPlayer_)+" / CMD",117,47,126,&lv_font_montserrat_14,ink);
  value_=label(screen_,"0",120,69,120,&lv_font_montserrat_32,ink);
  label(screen_,"LIMIT 21",133,120,94,&tab_font,ink);
  radialSector("Add 1",1,sectors,Plus,0,teal,ToolIcon::Plus);
  auto* mode=radialSector("",2,sectors,Mode,0,0x327c68,ToolIcon::LifeLink);mode_=lv_obj_get_child(mode,1);
  lv_obj_set_style_text_font(mode_,&tab_font,0);lv_obj_set_height(mode_,30);lv_label_set_long_mode(mode_,LV_LABEL_LONG_WRAP);
  if(sectors==6){auto* recipient=radialSector("",3,sectors,ToggleRecipient,0,0x427e91,ToolIcon::LifeLink);recipientLabel_=lv_obj_get_child(recipient,1);}
  auto* source=radialSector("",sectors-2,sectors,CycleSource,0,0x7c58ba,ToolIcon::Reset);detail_=lv_obj_get_child(source,1);
  lv_obj_set_style_text_font(detail_,&tab_font,0);lv_obj_set_height(detail_,30);lv_label_set_long_mode(detail_,LV_LABEL_LONG_WRAP);
  radialSector("Remove 1",sectors-1,sectors,Minus,0,red,ToolIcon::Minus);
  radialBack(CloseDial);

 }
}
void AppUI::buildDuelDial() {
 if(!idleLifeView_){
  arc(screen_,342,9,0,180,0x102c37,171);
  arc(screen_,342,9,180,360,0x261e3c,171);
  auto* divider=box(screen_,10,179,340,2,0x42506c);
  lv_obj_remove_flag(divider,LV_OBJ_FLAG_CLICKABLE);
 }

 bool network=networkFace();
 auto peers=network?multiplayer_->opponents():std::vector<NetworkPlayer>{};
 for(unsigned side=0;side<2;++side){
  bool north=side==1;
  auto* target=box(screen_,0,north?0:180,360,180);
  lv_obj_set_style_bg_opa(target,LV_OPA_TRANSP,0);
  lv_obj_set_style_radius(target,0,0);
  lv_obj_add_flag(target,LV_OBJ_FLAG_ADV_HITTEST);
  lv_obj_add_flag(target,LV_OBJ_FLAG_PRESS_LOCK);
  bindings_.push_back({this,NoAction,side+1});
  lv_obj_add_event_cb(target,duelTouch,LV_EVENT_ALL,&bindings_.back());

  duelScores_[side]=label(screen_,"",104,0,152,&lv_font_montserrat_48);
  if(north)faceNorth(duelScores_[side]);
  if(idleLifeView_)continue;
  std::string name=side?(peers.empty()?"P2":peers.front().name):(network?profile_->name():"P1");
  duelNames_[side]=label(screen_,name,114,north?141:203,132,&lv_font_montserrat_14,duelColors[side]);
  if(north)faceNorth(duelNames_[side]);
  if(!north||!network||multiplayer_->canEditDuelOpponent()){
   int x=north?77:261,centerY=duelScoreY[side];
   label(screen_,LV_SYMBOL_UP,x,centerY-29,22,&lv_font_montserrat_20,duelColors[side]);
   label(screen_,LV_SYMBOL_DOWN,x,centerY+7,22,&lv_font_montserrat_20,duelColors[side]);
  }
 }
 if(idleLifeView_)return;

 auto* gear=button(screen_,LV_SYMBOL_SETTINGS,158,158,44,44,OpenGear);
 lv_obj_set_style_radius(gear,LV_RADIUS_CIRCLE,0);
 lv_obj_set_style_pad_all(gear,0,0);
 lv_obj_set_style_border_color(gear,lv_color_hex(violet),0);
 auto* glyph=lv_obj_get_child(gear,0);
 lv_obj_set_style_text_font(glyph,&lv_font_montserrat_32,0);
 lv_obj_set_width(glyph,LV_SIZE_CONTENT);
 lv_obj_set_height(glyph,LV_SIZE_CONTENT);
 lv_obj_center(glyph);

 status_=label(screen_,"",85,315,190,&tab_font,ink);
 undo_=button(screen_,"Undo",27,164,122,31,RecentUndo);
 battery_=box(screen_,270,173,26,14,background);
 lv_obj_set_style_bg_opa(battery_,LV_OPA_TRANSP,0);
 lv_obj_remove_flag(battery_,LV_OBJ_FLAG_CLICKABLE);
}
void AppUI::duelTouch(lv_event_t* event) {
 auto* binding=static_cast<Binding*>(lv_event_get_user_data(event));
 auto& ui=*binding->ui;
 auto code=lv_event_get_code(event);
 if(code==LV_EVENT_HIT_TEST){
  auto* hit=static_cast<lv_hit_test_info_t*>(lv_event_get_param(event));
  lv_area_t area;lv_obj_get_coords(ui.screen_,&area);
  int x=hit->point->x-area.x1-180,y=hit->point->y-area.y1-180;
  hit->res=x*x+y*y<=174*174;
  return;
 }
 if(code==LV_EVENT_PRESS_LOST||!ui.hardware_.powered()){
  ui.duelTouchActive_=false;
  return;
 }
 if(ui.view_!=View::Home||!ui.duelDial())return;
 if(code==LV_EVENT_PRESSED){
  ui.duelPlayer_=binding->arg;
  ui.duelTouchY_=ui.hardware_.touch().y;
  ui.duelTouchActive_=true;
  ui.notice_.clear();
  ui.refreshDirty_=true;
 }else if(ui.duelTouchActive_&&(code==LV_EVENT_PRESSING||code==LV_EVENT_RELEASED)){
  constexpr int pixelsPerLife=12;
  int movement=(ui.hardware_.touch().y-ui.duelTouchY_)/pixelsPerLife;
  if(movement){
   ui.duelTouchY_+=movement*pixelsPerLife;
   ui.game_.setActionTime(lv_tick_get());
   ui.adjustDuelLife(ui.duelPlayer_==2?movement:-movement);
  }
  if(code==LV_EVENT_RELEASED)ui.duelTouchActive_=false;
 }
}
void AppUI::refreshDuelDial() {
 auto opponentLife=game_.life(2);
 if(networkFace()){
  auto peers=multiplayer_->opponents();
  if(!peers.empty())opponentLife=peers.front().life;
 }
 std::int64_t scores[]{game_.life(1),opponentLife};
 for(unsigned side=0;side<2;++side){
  auto value=std::to_string(scores[side]);
  auto* score=duelScores_[side];
  const lv_font_t* font=&tab_font;
  for(const auto* candidate:{&life_digits,&lv_font_montserrat_48,&lv_font_montserrat_32,&lv_font_montserrat_20,&lv_font_montserrat_14}){
   if(lv_text_get_width(value.c_str(),value.size(),candidate,0)<=148){font=candidate;break;}
  }
  textFont(score,font);
  lv_obj_set_height(score,font->line_height);
  lv_obj_set_y(score,duelScoreY[side]-font->line_height/2);
  text(score,value);
  if(idleLifeView_)continue;
  textColor(score,lv_color_hex(scores[side]<=0?red:ink));
  textColor(duelNames_[side],lv_color_hex(side+1==duelPlayer_?duelColors[side]:ink));
 }
 if(idleLifeView_)return;
 refreshBattery();
 std::string status=notice_;
 if(status.empty()&&game_.poisonWarning())status="POISON LIMIT REACHED";
 if(status.empty()&&networkFace())status=multiplayer_->error();
 text(status_,status);
 auto undo=game_.recentUndoLabel(lv_tick_get());
 undoCurvedText_=undo.empty()?"Undo":undo;
 text(lv_obj_get_child(undo_,0),undoCurvedText_);
 if(undo.empty())lv_obj_add_state(undo_,LV_STATE_DISABLED);else lv_obj_remove_state(undo_,LV_STATE_DISABLED);
}
bool AppUI::lifeHoldPositionValid() const {
 if(idleLifeView_){auto point=hardware_.touch();lv_area_t area;lv_obj_get_coords(screen_,&area);int x=point.x-area.x1,y=point.y-area.y1;return (x-180)*(x-180)+(y-180)*(y-180)<=176*176&&(lifeHoldSign_>0?x>=180:x<180);}
 if(redesignedFace(displayFaceDesign()))return redesignedLifeHoldValid();
 auto point=hardware_.touch();lv_area_t area;lv_obj_get_coords(screen_,&area);
 int x=point.x-area.x1,y=point.y-area.y1,dx=x-180,dy=y-190;
 return dx*dx+dy*dy<=108*108 && dx*dx+dy*dy>23*23 && (lifeHoldSign_>0?x>=180:x<180);
}
void AppUI::repeatLifeHold(std::uint32_t now) {
 if(!lifeHoldActive_||lifeHoldCancelled_)return;
 if(view_!=View::Home||selectedPlayer_!=1||!hardware_.powered()||!lifeHoldPositionValid()){lifeHoldActive_=false;lifeHoldCancelled_=true;return;}
 auto due=static_cast<std::uint32_t>(now-lifeHoldStarted_)/1000;
 if(due>lifeHoldRepeats_){game_.setActionTime(now);game_.adjustLife(static_cast<std::int64_t>(due-lifeHoldRepeats_)*5*lifeHoldSign_);lifeHoldRepeats_=due;}
}
void AppUI::lifeTouch(lv_event_t* event) {
 auto* binding=static_cast<Binding*>(lv_event_get_user_data(event));auto& self=*binding->ui;
 if(!self.hardware_.powered())return;
 switch(lv_event_get_code(event)) {
  case LV_EVENT_PRESSED:self.lifeHoldActive_=true;self.lifeHoldCancelled_=false;self.lifeHoldSign_=binding->arg?1:-1;self.lifeHoldStarted_=lv_tick_get();self.lifeHoldRepeats_=0;break;
  case LV_EVENT_RELEASED:self.repeatLifeHold(lv_tick_get());self.lifeHoldActive_=false;break;
  case LV_EVENT_PRESS_LOST:self.lifeHoldActive_=false;self.lifeHoldCancelled_=true;break;
  case LV_EVENT_CLICKED:
   if(!self.lifeHoldCancelled_ && self.lifeHoldRepeats_==0 && self.view_==View::Home && self.selectedPlayer_==1 && self.lifeHoldPositionValid()){self.game_.setActionTime(lv_tick_get());self.game_.adjustLife(binding->arg?1:-1);}break;
  default:break;
 }
}
lv_obj_t* AppUI::roundPopup() {
 auto* modal=box(screen_,37,61,286,286);lv_obj_set_style_radius(modal,LV_RADIUS_CIRCLE,0);
 lv_obj_set_style_border_width(modal,2,0);lv_obj_set_style_border_color(modal,lv_color_hex(violet),0);
 lv_obj_set_style_clip_corner(modal,true,0);lv_obj_remove_flag(modal,LV_OBJ_FLAG_CLICKABLE);return modal;
}
lv_obj_t* AppUI::cutButton(lv_obj_t* circle,const std::string& value,int x,int y,int w,int h,Action action,std::uint32_t arg) {
 lv_obj_update_layout(circle);lv_area_t parentArea,screenArea;lv_obj_get_coords(circle,&parentArea);lv_obj_get_coords(screen_,&screenArea);
 auto* control=button(circle,value,x-(parentArea.x1-screenArea.x1),y-(parentArea.y1-screenArea.y1),w,h,action,arg);
 lv_obj_add_flag(control,LV_OBJ_FLAG_ADV_HITTEST);lv_obj_add_event_cb(control,circularClipHit,LV_EVENT_HIT_TEST,nullptr);
 double radius=std::min(lv_area_get_width(&parentArea),lv_area_get_height(&parentArea))/2.0;
 double cx=(parentArea.x1+parentArea.x2)/2.0-screenArea.x1,cy=(parentArea.y1+parentArea.y2)/2.0-screenArea.y1;
 double dy=y+h/2.0-cy,half=std::sqrt(std::max(0.0,radius*radius-dy*dy));
 double visibleCenter=(std::max(static_cast<double>(x),cx-half)+std::min(static_cast<double>(x+w),cx+half))/2;
 lv_obj_align(lv_obj_get_child(control,0),LV_ALIGN_CENTER,static_cast<int>(std::round(visibleCenter-x-w/2.0)),0);
 return control;
}
void AppUI::partialDividers() {
 // Use the same two-pixel stroke and two-pixel clear gap as the inner rings.
 constexpr int stroke=2,gap=2,diameter=348-2*(stroke+gap);
 arc(screen_,diameter,(360-diameter)/2,204,220,violet,stroke);
 arc(screen_,diameter,(360-diameter)/2,320,336,violet,stroke);
 arc(screen_,diameter,(360-diameter)/2,38,142,violet,stroke);
 // Derive both ends from the circle intersections, so the joins touch exactly.
 static const auto turns=[](double radius) {
  std::array<std::array<lv_point_precise_t,2>,4> paths{};
  unsigned index=0;
  for(unsigned angle:{204u,38u}) {
   int y=static_cast<int>(std::round(180+radius*std::sin(angle*3.141592653589793/180)));
   int outerX=static_cast<int>(std::round(180-std::sqrt(radius*radius-(y-180)*(y-180))));
   int innerX=static_cast<int>(std::round(180-std::sqrt(112.0*112.0-(y-190)*(y-190))));
   paths[index++]={lv_point_precise_t{outerX,y},lv_point_precise_t{innerX,y}};
   paths[index++]={lv_point_precise_t{360-innerX,y},lv_point_precise_t{360-outerX,y}};
  }
  return paths;
 }(diameter/2.0-stroke/2.0);
 for(const auto& points:turns) {
  auto* line=lv_line_create(screen_);lv_line_set_points(line,points.data(),2);
  lv_obj_set_style_line_color(line,lv_color_hex(violet),0);lv_obj_set_style_line_width(line,2,0);
  lv_obj_set_style_line_rounded(line,true,0);lv_obj_remove_flag(line,LV_OBJ_FLAG_CLICKABLE);
 }
}
void AppUI::counterRockers() {
 auto* outer=box(screen_,8,8,344,344);lv_obj_set_style_bg_opa(outer,LV_OPA_TRANSP,0);
 lv_obj_set_style_radius(outer,LV_RADIUS_CIRCLE,0);lv_obj_set_style_clip_corner(outer,true,0);lv_obj_remove_flag(outer,LV_OBJ_FLAG_CLICKABLE);
 for(unsigned side=0;side<2;++side) {
  for(unsigned up=0;up<2;++up) {
   auto* b=cutButton(outer,up?LV_SYMBOL_PLUS:LV_SYMBOL_MINUS,side?219:-4,up?115:229,145,up?51:52,SideStep,side*2+up);
   auto accent=up?teal:red;
   lv_obj_set_style_pad_all(b,0,0);
   lv_obj_set_style_border_color(b,lv_color_hex(accent),0);lv_obj_set_style_border_width(b,2,0);
   lv_obj_set_style_bg_color(b,lv_color_hex(up?0x092b2a:0x28131f),0);lv_obj_set_style_radius(b,8,0);
   auto* mark=lv_obj_get_child(b,0);lv_obj_set_width(mark,34);lv_obj_set_height(mark,36);
   lv_obj_set_style_text_font(mark,&lv_font_montserrat_32,0);lv_obj_set_style_text_color(mark,lv_color_hex(accent),0);
   double buttonY=up?115:229,buttonH=up?51:52,centerY=buttonY+buttonH/2;
   double outerLeft=180-std::sqrt(172.0*172.0-(centerY-180)*(centerY-180));
   double innerLeft=180-std::sqrt(112.0*112.0-(centerY-190)*(centerY-190));
   double centerX=(outerLeft+innerLeft)/2;if(side)centerX=360-centerX;
   lv_obj_set_align(mark,LV_ALIGN_TOP_LEFT);
   lv_obj_set_pos(mark,static_cast<int>(std::round(centerX-(side?219:-4)-17)),static_cast<int>(std::round((buttonH-36)/2)));
   // Center the visible symbol rather than Font Awesome's asymmetric bearings.
   lv_obj_set_style_translate_x(mark,-2,0);lv_obj_set_style_translate_y(mark,up?-1:0,0);
  }
 }
}
void AppUI::curvedUndoText(const std::string& value) {
 if(freezeUndoCaption_)return;
 if(value==undoCurvedText_)return;undoCurvedText_=value;
 ScopedWork timing(hardware_.profiler(),Work::UndoLabel);
 // Keep the complete label for semantic lookup; render its letters on the arc.
 auto* semantic=lv_obj_get_child(undo_,0);
 // Opacity zero still invalidates its entire 156px text box. Lay out this
 // lookup label once, then hide it so only the visible, changed glyphs redraw.
 if(!lv_obj_has_flag(semantic,LV_OBJ_FLAG_HIDDEN)){lv_obj_update_layout(undo_);lv_obj_add_flag(semantic,LV_OBJ_FLAG_HIDDEN);}
 text(semantic,value);
 unsigned child=1;
 const auto* font=&lv_font_montserrat_14;
 double width=lv_text_get_width(value.c_str(),static_cast<uint32_t>(value.size()),font,0),offset=-width/2;
 constexpr double radius=148,pi=3.141592653589793;
 for(char character:value) {
  std::string glyph(1,character);int advance=lv_text_get_width(glyph.c_str(),1,font,0);
  double angle=pi/2-(offset+advance/2.0)/radius;
  if(character!=' '){
   auto* letter=child<lv_obj_get_child_count(undo_)?lv_obj_get_child(undo_,child):label(undo_,glyph,0,0,0,font,ink);
   ++child;if(lv_obj_has_flag(letter,LV_OBJ_FLAG_HIDDEN))lv_obj_remove_flag(letter,LV_OBJ_FLAG_HIDDEN);text(letter,glyph);lv_obj_set_size(letter,advance+2,font->line_height);
   auto opacity=value=="Undo"?LV_OPA_40:LV_OPA_COVER;
   if(lv_obj_get_style_text_opa(letter,0)!=opacity)lv_obj_set_style_text_opa(letter,opacity,0);
   lv_obj_set_pos(letter,static_cast<int>(std::round(163+radius*std::cos(angle)-(advance+2)/2.0)),static_cast<int>(std::round(163+radius*std::sin(angle)-font->line_height/2.0)));
   if(lv_obj_get_style_transform_pivot_x(letter,0)!=(advance+2)/2)lv_obj_set_style_transform_pivot_x(letter,(advance+2)/2,0);
   if(lv_obj_get_style_transform_pivot_y(letter,0)!=font->line_height/2)lv_obj_set_style_transform_pivot_y(letter,font->line_height/2,0);
   int rotation=(static_cast<int>(std::round((angle*180/pi-90)*10))+3600)%3600;
   if(lv_obj_get_style_transform_rotation(letter,0)!=rotation)lv_obj_set_style_transform_rotation(letter,rotation,0);lv_obj_remove_flag(letter,LV_OBJ_FLAG_CLICKABLE);
  }
  offset+=advance;
 }
 while(child<lv_obj_get_child_count(undo_)){auto* letter=lv_obj_get_child(undo_,child++);if(!lv_obj_has_flag(letter,LV_OBJ_FLAG_HIDDEN))lv_obj_add_flag(letter,LV_OBJ_FLAG_HIDDEN);}
}
std::vector<AppUI::RenderTrial> AppUI::benchmarkUndoDrawing(){
 if(view_!=View::Home||selectedPlayer_!=1||transitionActive_||!hardware_.powered()||
    (multiplayer_&&multiplayer_->attached())||(hardware_.profiler()&&hardware_.profiler()->recording()))return {};
 // Never serialize or write a benchmark match. Preserve history, recent Undo,
 // counters and model revision along with life, then rebuild the original face.
 auto savedGame=game_;
 std::vector<RenderTrial> trials;trials.reserve(72);
 for(unsigned phase=0;phase<3;++phase){
  freezeUndoCaption_=false;game_.startNewGame(4,GameFormat::Commander);
  transitionPending_=false;build();refresh();lv_obj_update_layout(screen_);
  auto* display=lv_obj_get_display(screen_);lv_refr_now(display);
  for(unsigned step=0;step<28;++step){
   if(step==4)freezeUndoCaption_=phase==1;
   auto start=std::chrono::steady_clock::now();
   game_.setActionTime(lv_tick_get());game_.adjustLife(1);refreshDial();
   lv_obj_update_layout(screen_);lv_refr_now(display);
   auto micros=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
   if(step>=4)trials.push_back({phase,static_cast<std::uint64_t>(micros)});
  }
 }
 freezeUndoCaption_=false;game_=std::move(savedGame);
 transitionPending_=false;build();refresh();lv_obj_update_layout(screen_);lv_refr_now(lv_obj_get_display(screen_));
 return trials;
}
void AppUI::undoSectorHit(lv_event_t* event) {
 auto* self=static_cast<AppUI*>(lv_event_get_user_data(event));auto* hit=static_cast<lv_hit_test_info_t*>(lv_event_get_param(event));lv_area_t area;lv_obj_get_coords(self->screen_,&area);
 double x=hit->point->x-area.x1-180,y=hit->point->y-area.y1-180;double angle=std::atan2(y,x)*180/3.141592653589793;
 hit->res=x*x+y*y>=134*134&&x*x+y*y<=164*164&&angle>=60&&angle<=120;
}
void AppUI::counterShortcuts() {
 for(unsigned i=0;i<2;++i) {
  auto counter=game_.state().shortcuts[i];auto color=violet;
  auto* b=button(screen_,"",i?303:13,173,44,44,OpenPicker,i);
  lv_obj_set_style_pad_all(b,0,0);lv_obj_set_style_radius(b,LV_RADIUS_CIRCLE,0);lv_obj_set_style_border_color(b,lv_color_hex(color),0);lv_obj_set_style_border_width(b,2,0);lv_obj_clean(b);
  drawToolIcon(b,counterIcon(static_cast<unsigned>(counter)),6,4,counterColor(static_cast<unsigned>(counter)));
  // Root-level badges avoid being clipped by the shortcut button's rounded edge.
  auto* badge=button(screen_,"",i?323:34,201,22,22,OpenPicker,i);
  lv_obj_set_style_pad_all(badge,0,0);lv_obj_set_style_radius(badge,LV_RADIUS_CIRCLE,0);lv_obj_set_style_border_width(badge,1,0);lv_obj_set_style_border_color(badge,lv_color_hex(color),0);lv_obj_set_style_bg_color(badge,lv_color_hex(background),0);lv_obj_clean(badge);
  auto* count=label(badge,"0",0,0,18,&lv_font_montserrat_14,color);lv_obj_center(count);if(i)poison_=count;else aux_=count;
 }
}
void AppUI::buildPicker() {
 const Counter counters[]{Counter::Treasure,Counter::Poison,Counter::Energy,Counter::Experience,Counter::Spells,Counter::Rad,Counter::Shield};
 for(unsigned i=0;i<7;++i){auto c=counters[i];auto* tile=radialSector(c==Counter::Spells?"STORM":counterName(c),i,7,ChooseShortcut,static_cast<unsigned>(c),counterColor(static_cast<unsigned>(c)),counterIcon(static_cast<unsigned>(c)));
  auto* title=lv_obj_get_child(tile,1);lv_obj_set_style_text_font(title,&tab_font,0);lv_obj_set_height(title,tab_font.line_height);
  double angle=(270+360.0*i/7)*3.141592653589793/180;int x=150+112*std::cos(angle),y=150+112*std::sin(angle);
  label(tile,std::to_string(game_.player().counters[static_cast<unsigned>(c)]),x-27,y+19,54,&lv_font_montserrat_14,0xffffff);
  if(c==game_.state().shortcuts[pickerSide_]){auto* mark=label(tile,LV_SYMBOL_OK,x-8,y-42,16,&lv_font_montserrat_14,0xffffff);lv_obj_remove_flag(mark,LV_OBJ_FLAG_CLICKABLE);}
 }
 radialBack();
}
void AppUI::refreshTabs() {
 const auto& state=game_.state();
 for(unsigned i=0;i<tabValues_.size();++i)if(tabValues_[i]) {
  std::int64_t value=game_.player().life;
  if(i>0){if(networkFace()){auto others=multiplayer_->opponents();if(i-1<others.size())value=others[i-1].life;text(tabValues_[i],std::to_string(value));continue;}value=game_.life(i+1);if(usesCommanderDamage(state.format)){value=0;for(const auto& s:state.sources)if(s.owner==i+1)value=std::max(value,s.damage);}}
  text(tabValues_[i],std::to_string(value));
 }
 }
void AppUI::refreshBattery() {
 if(!battery_)return;
 auto reading=hardware_.battery();unsigned percent=std::min(reading.percent,100u);
 int state=reading.externalPower?7:!reading.available?-1:reading.charging?6:percent<=5?0:percent<=20?1:percent<=40?2:percent<=60?3:percent<=80?4:5;
 if(state==batteryState_)return;batteryState_=state;lv_obj_clean(battery_);
 auto part=[&](int x,int y,int w,int h,unsigned color){auto* obj=box(battery_,x,y,w,h,color);lv_obj_set_style_radius(obj,0,0);lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);return obj;};
 auto* body=part(0,1,24,12,background);lv_obj_set_style_radius(body,2,0);lv_obj_set_style_border_width(body,1,0);lv_obj_set_style_border_color(body,lv_color_hex(ink),0);
 part(24,5,2,4,ink);
 if(state==7){label(battery_,LV_SYMBOL_USB,4,0,20,&lv_font_montserrat_14,ink);return;}
 const unsigned colors[]={0xd52942,0xd52942,0xf15b29,0xf6b541,0x4db748,0x00854c,0x00854c};
 if(state>=1&&state<=5)for(int i=0;i<state;++i)part(2+4*i,3,3,8,colors[state]);
 if(state==0||state==6){
  if(state==6)part(2,3,20,8,colors[state]);
  static const lv_point_precise_t bolt[]={{14,2},{10,7},{14,7},{10,12}};
  auto* line=lv_line_create(battery_);lv_line_set_points(line,bolt,4);lv_obj_set_style_line_width(line,2,0);lv_obj_set_style_line_color(line,lv_color_hex(state==0?colors[0]:ink),0);lv_obj_remove_flag(line,LV_OBJ_FLAG_CLICKABLE);
 }
 if(state<0)part(9,6,6,1,muted);
}
void AppUI::refreshDial() {
 if(duelDial()){refreshDuelDial();return;}
 if(idleLifeView_){refreshIdleDial();return;}
 refreshBattery();
 refreshTabs();
 if(selectedPlayer_==1) {
  if(redesignedFace(displayFaceDesign())){refreshFaceLayout();return;}
  auto number=std::to_string(game_.player().life);if(game_.player().life>=0 && number.size()<2)number="0"+number;auto split=(number.size()+1)/2;
  auto left=number.substr(0,split),right=number.substr(split);auto longest=std::max(left.size(),right.size());
  const auto* font=longest<=1?&life_digits:longest<=2?&lv_font_montserrat_48:longest<=3?&lv_font_montserrat_32:longest<=6?&lv_font_montserrat_20:&lv_font_montserrat_14;
  int width=longest<=1?68:longest<=3?76:longest<=6?88:92;
  int leftX=longest<=1?94:longest<=3?90:longest<=6?76:70;
  int rightX=longest<=1?198:longest<=3?194:longest<=6?196:198;
  for(auto* part:{value_,lifeRight_}){textFont(part,font);lv_obj_set_height(part,font->line_height);lv_obj_set_width(part,width);lv_obj_set_y(part,190-font->line_height/2);}
  lv_obj_set_x(value_,leftX);lv_obj_set_x(lifeRight_,rightX);text(value_,left);text(lifeRight_,right);
  bool noLife=game_.player().life<=0,poison=game_.poisonWarning(),commander=game_.commanderWarning();
  bool lethal=noLife||poison||commander;std::string info;
  if(noLife)info="LIFE 0 OR LESS";
  if(poison)info=info.empty()?"POISON LIMIT\nREACHED":"LIFE / POISON";
  if(commander)info=info.empty()?"21 COMMANDER\nDAMAGE":noLife&&poison?"LIFE / POISON\n/ CMD":noLife?"LIFE /\nCOMMANDER":"POISON /\nCOMMANDER";
  if(!lethal&&game_.player().monarch)info="MONARCH";
  if(!lethal&&networkFace()&&!multiplayer_->error().empty())info=multiplayer_->error();
  text(lifeMarker_,lethal?"\xef\x95\x8c":"\xef\x80\x84");textColor(lifeMarker_,lethal?lv_color_white():lv_color_hex(0xff2449));
  text(status_,info);textColor(status_,lethal?lv_color_white():lv_color_hex(teal));
  auto undoLabel=game_.recentUndoLabel(lv_tick_get());curvedUndoText(undoLabel.empty()?"Undo":undoLabel);
  if(undoLabel.empty())lv_obj_add_state(undo_,LV_STATE_DISABLED);else lv_obj_remove_state(undo_,LV_STATE_DISABLED);
  if(undoArc_){auto color=lv_color_hex(undoLabel.empty()?0x303c43:0x17586a);if(!lv_color_eq(lv_obj_get_style_arc_color(undoArc_,LV_PART_MAIN),color))lv_obj_set_style_arc_color(undoArc_,color,LV_PART_MAIN);}
  for(unsigned side=0;side<2;++side) {
   auto* count=side?poison_:aux_;auto value=std::to_string(game_.player().counters[static_cast<unsigned>(game_.state().shortcuts[side])]);
   if(value!=lv_label_get_text(count)){
    text(count,value);int width=std::clamp(static_cast<int>(value.size())*9+8,22,44);
    auto* badge=lv_obj_get_parent(count);lv_obj_set_width(badge,width);lv_obj_set_x(badge,(side?345:56)-width);lv_obj_set_width(count,width-4);lv_obj_center(count);
   }
  }
  if(displayFaceDesign())refreshFaceConcept();
 }else {
  if(networkFace()){auto others=multiplayer_->opponents();if(selectedPlayer_-2<others.size())number(value_,std::to_string(others[selectedPlayer_-2].life));return;}
  if(!usesCommanderDamage(game_.state().format)){number(value_,std::to_string(game_.life(selectedPlayer_)));lv_obj_set_style_text_color(value_,lv_color_hex(game_.life(selectedPlayer_)<=0?red:ink),0);return;}
  auto* source=game_.source(sourceId_);
  number(value_,std::to_string(source?source->damage:0));
  text(detail_,source?source->name:"No commander source");
  if(recipientLabel_)text(recipientLabel_,std::string("To P")+std::to_string(source?source->recipient:1));
  lv_obj_set_style_text_color(value_,lv_color_hex(source&&source->damage>=21?red:ink),0);
  text(mode_,subtractLife_?"Life linked: ON / 21":"Record only / 21");
 }
}
}
