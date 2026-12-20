#include <functional>
#include "lvgl.h"
#include "ui/AppUI.hpp"
#include "core/AppInfo.hpp"
#include "platform/RoundDisplay.hpp"
#include "ui/FaceDesigns.hpp"
#include "SimulatorHardware.hpp"
#include "third_party/json.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <limits>
#include <cmath>
namespace {
constexpr int size=360;
mtg::SimulatorHardware hardware;
mtg::GameState game;
mtg::AppUI* app;
class TestUpdate final:public mtg::IFirmwareUpdate {
public:mtg::UpdateStatus current;unsigned checks=0,setups=0,cancels=0;
 mtg::UpdateStatus status()const override{return current;}
 void check()override{++checks;current.phase=mtg::UpdatePhase::Current;current.message="You have the latest firmware";++current.revision;}
 void install()override{}
 void setup()override{++setups;current.phase=mtg::UpdatePhase::Setup;current.setupNetwork="ARCANA-SETUP-1234ABCD";current.setupPassword="001122334455";++current.revision;}
 void cancel()override{++cancels;if(current.phase==mtg::UpdatePhase::Setup){current.phase=mtg::UpdatePhase::Offline;++current.revision;}}
};
class TestRandom final:public mtg::IRandom {
public:
 std::vector<unsigned> values{1,0,4,19,6,2,9,8};std::size_t index=0;
 unsigned uniform(unsigned lower,unsigned upper)override {
  if(index>=values.size()||values[index]<lower||values[index]>upper){std::cerr<<"Invalid random test sequence";std::exit(1);}return values[index++];
 }
};
class ProfileMemory final:public mtg::IStorage {public:std::string value;unsigned saves=0;bool load(std::string& data,std::string&)override{data=value;return true;}bool save(const std::string& data,std::string&)override{++saves;value=data;return true;}};
class UIWire final:public mtg::IPeerTransport {public:std::vector<mtg::PeerPacket> incoming,sent;std::string empty;bool send(const std::string& endpoint,const std::string& data)override{sent.push_back({endpoint,data});return true;}std::vector<mtg::PeerPacket> receive()override{auto result=std::move(incoming);incoming.clear();return result;}const std::string& error()const override{return empty;}};
std::vector<uint32_t> pixels(size*size);
unsigned flushCount=0;
std::uint64_t flushedPixels=0;
void check(bool condition,const std::string& message) {
 if(!condition){std::cerr<<"UI: "<<message<<'\n';std::exit(1);}
}
void flush(lv_display_t* d,const lv_area_t* a,uint8_t* data) {
 ++flushCount;
 flushedPixels+=static_cast<std::uint64_t>(lv_area_get_width(a))*lv_area_get_height(a);
 for(int y=a->y1;y<=a->y2;++y){
  for(int x=a->x1;x<=a->x2;++x)pixels[y*size+x]=reinterpret_cast<uint32_t*>(data)[(y-a->y1)*(a->x2-a->x1+1)+x-a->x1];
  mtg::blackOutsideFace(&pixels[y*size+a->x1],a->x1,y,lv_area_get_width(a),1,4);
 }
 lv_display_flush_ready(d);
}
void read(lv_indev_t*,lv_indev_data_t* data) {
 auto t=hardware.touch();data->point.x=t.x;data->point.y=t.y;data->state=t.pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
void tick(int times=4) {for(int i=0;i<times;++i){app->update();lv_tick_inc(20);lv_timer_handler();}}
void checkFullRedrawMatches(const std::string& description,int uniformTolerance=0){
 auto incremental=pixels;lv_obj_invalidate(lv_screen_active());tick();
 if(pixels==incremental)return;
 unsigned count=0;int minX=360,minY=360,maxX=0,maxY=0,maxDifference=0;bool centerMatches=true;
 for(int y=0;y<size;++y)for(int x=0;x<size;++x){auto a=incremental[y*size+x],b=pixels[y*size+x];if(a!=b){++count;minX=std::min(minX,x);minY=std::min(minY,y);maxX=std::max(maxX,x);maxY=std::max(maxY,y);for(int shift:{0,8,16}){auto difference=std::abs(static_cast<int>((a>>shift)&255)-static_cast<int>((b>>shift)&255));maxDifference=std::max(maxDifference,difference);if(x>=80&&x<280&&y>=110&&y<285&&difference>1)centerMatches=false;}}}
 // LVGL's rotated glyph edges can round differently with a different
 // clipping rectangle (13 pixels in the reference capture). Keep central life,
 // battery and warning pixels exact to one level, and bound edge variation.
 // Scaled text can round differently across clipped ARGB layers. A uniform
 // tolerance still rejects stale pixels anywhere in the complete face.
 bool matches=uniformTolerance>0?maxDifference<=uniformTolerance:centerMatches&&count<=64&&maxDifference<=24;
 if(!matches){
  std::cout<<"Pixel differences: "<<count<<" bounds "<<minX<<','<<minY<<" - "<<maxX<<','<<maxY<<" max channel "<<maxDifference<<'\n';
 }
 check(matches,description+": partial redraw must match a full redraw without stale pixels");
}
lv_obj_t* find(lv_obj_t* parent,const std::string& text) {
 if(lv_obj_check_type(parent,&lv_label_class) && text==lv_label_get_text(parent))return parent;
 for(unsigned i=0;i<lv_obj_get_child_count(parent);++i)if(auto* found=find(lv_obj_get_child(parent,i),text))return found;
 return nullptr;
}
lv_obj_t* findQr(lv_obj_t* parent){
 if(lv_obj_check_type(parent,&lv_qrcode_class))return parent;
 for(unsigned i=0;i<lv_obj_get_child_count(parent);++i)if(auto* found=findQr(lv_obj_get_child(parent,i)))return found;
 return nullptr;
}
void click(const std::string& text) {
 tick();auto* target=find(lv_screen_active(),text);auto* wedgeLabel=(text.size()==2&&text[0]=='P'&&text[1]>='2'&&text[1]<='6')?target:nullptr;check(target!=nullptr,"missing label: "+text);auto* labelTarget=target;bool wedge=target==wedgeLabel||text=="New Game"||text=="Flip Coin"||text=="Roll"||text=="End Game"||text=="Brightness";
 while(target && !lv_obj_check_type(target,&lv_button_class))target=lv_obj_get_parent(target);
 check(target!=nullptr,"no button for: "+text);wedge=wedge||((lv_obj_get_width(target)==300||lv_obj_get_width(target)==326||lv_obj_get_width(target)==340)&&lv_obj_get_height(target)==lv_obj_get_width(target));
 lv_obj_scroll_to_view_recursive(target,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());tick();
 lv_area_t a;lv_obj_get_coords(wedge?labelTarget:target,&a);int x=(a.x1+a.x2)/2,y=(a.y1+a.y2)/2;
 check(x>=0&&x<size&&y>=0&&y<size,"offscreen button: "+text);
 hardware.setTouch({x,y,true});tick(5);hardware.setTouch({x,y,false});tick(5);
}
lv_obj_t* labelAt(lv_obj_t* parent,int x,int y) {
 if(lv_obj_check_type(parent,&lv_label_class)){lv_area_t a;lv_obj_get_coords(parent,&a);if(x>=a.x1&&x<=a.x2&&y>=a.y1&&y<=a.y2)return parent;}
 for(unsigned i=0;i<lv_obj_get_child_count(parent);++i)if(auto* found=labelAt(lv_obj_get_child(parent,i),x,y))return found;return nullptr;
}
void checkDeath(const std::string& reason) {
 auto* skull=find(lv_screen_active(),"\xef\x95\x8c");auto* explanation=find(lv_screen_active(),reason);
 check(skull&&explanation,"skull and defeat reason present");
 lv_area_t marker;lv_obj_get_coords(skull,&marker);check(marker.y1==120&&marker.y2<168,"skull uses the new upper heart position");
 check(lv_color_eq(lv_obj_get_style_text_color(skull,0),lv_color_white())&&lv_color_eq(lv_obj_get_style_text_color(explanation,0),lv_color_white()),"skull and reason are white");
}
void clickAt(int x,int y) {hardware.setTouch({x,y,true});tick(5);hardware.setTouch({x,y,false});tick(5);}
void swipe(int x,int startY,int endY,int endX) {
 hardware.setTouch({x,startY,true});tick(5);
 hardware.setTouch({(x+endX)/2,(startY+endY)/2,true});tick(5);
 hardware.setTouch({endX,endY,true});tick(5);
 hardware.setTouch({endX,endY,false});tick(5);
}
void holdAt(int x,int y){hardware.setTouch({x,y,true});tick(35);hardware.setTouch({x,y,false});tick(5);}
void trackers(){app->openTrackers();tick();}
void rotate(int steps){hardware.rotate(steps);tick();}
void screenshot(const char* file) {
 tick();
 for(int y=0;y<size;++y)for(int x=0;x<size;++x){int dx=2*x+1-size,dy=2*y+1-size;
  if(dx*dx+dy*dy>4*mtg::faceRadius*mtg::faceRadius)check((pixels[y*size+x]&0xffffff)==0,"every screen must keep the panel perimeter black");
 }
 std::ofstream out(file,std::ios::binary);
 auto u16=[&](unsigned v){out.put(static_cast<char>(v));out.put(static_cast<char>(v>>8));};
 auto u32=[&](unsigned v){u16(v);u16(v>>16);};
 out.write("BM",2);u32(54+size*size*4);u32(0);u32(54);u32(40);u32(size);u32(size);u16(1);u16(32);u32(0);u32(size*size*4);u32(2835);u32(2835);u32(0);u32(0);
 for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)u32(pixels[y*size+x]);
}
}
int main() {
 lv_init();auto* display=lv_display_create(size,size);std::vector<uint32_t> buffer(size*40);
 lv_display_set_buffers(display,buffer.data(),nullptr,static_cast<uint32_t>(buffer.size()*4),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
 auto* input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,read);
 lv_obj_set_style_bg_color(lv_screen_active(),lv_color_hex(0),0);
 auto* device=lv_obj_create(lv_screen_active());lv_obj_set_size(device,size,size);lv_obj_set_pos(device,0,0);
 TestRandom random;TestUpdate updates;mtg::AppUI ui(game,hardware,device,random,nullptr,nullptr,&updates);app=&ui;tick();screenshot("ui-startup.bmp");
 check(find(lv_screen_active(),"New Game")&&find(lv_screen_active(),"Update")&&find(lv_screen_active(),"About")&&!find(lv_screen_active(),"Continue"),"startup offers New Game, Update and About");
 check(lv_obj_has_state(lv_obj_get_parent(find(lv_screen_active(),"Update")),LV_STATE_DISABLED),"Update is disabled until a newer release is known");
 click("About");check(find(lv_screen_active(),"A R C A N A")&&find(lv_screen_active(),std::string("Version ")+mtg::appInfo::version),"About shows product and installed version");check(find(lv_screen_active(),"https://nova-dynamics.ch")&&find(lv_screen_active(),"MagicTG Kreuzlingen")&&!find(lv_screen_active(),"michaeldengl@hotmail.com"),"About shows the website in place of the personal email");
 screenshot("ui-about.bmp");click("https://nova-dynamics.ch");check(find(lv_screen_active(),"NOVA DYNAMICS")&&findQr(lv_screen_active())&&lv_obj_is_visible(findQr(lv_screen_active())),"website opens an unobstructed QR screen");screenshot("ui-website.bmp");click("Back");check(find(lv_screen_active(),"https://nova-dynamics.ch"),"website QR Back returns to About");click("MagicTG Kreuzlingen");screenshot("ui-whatsapp.bmp");click("Back");click("Wi-Fi & Updates");click("Check");check(updates.checks==1,"manual release check reaches the update service");click("Back");check(find(lv_screen_active(),std::string("Version ")+mtg::appInfo::version),"updates Back returns one step to About");click("Back");
 click("About");click("Wi-Fi & Updates");click("Wi-Fi setup");tick();
 auto* setupQr=findQr(lv_screen_active());check(updates.setups==1&&setupQr&&lv_obj_is_visible(setupQr),"Wi-Fi setup displays a QR for the active temporary network");
 screenshot("ui-wifi-setup.bmp");
 lv_area_t qrArea,setupBackArea;lv_obj_get_coords(setupQr,&qrArea);lv_obj_get_coords(lv_obj_get_parent(find(lv_screen_active(),"Back")),&setupBackArea);
 check(qrArea.y2<setupBackArea.y1&&qrArea.x1>=72&&qrArea.x2<=288,"Back and the round screen leave the Wi-Fi QR unobstructed");
 check(find(lv_screen_active(),"If needed: http://192.168.4.1"),"Wi-Fi setup retains the manual page address");
 updates.current.phase=mtg::UpdatePhase::Connecting;updates.current.message="Connecting to Wi-Fi...";++updates.current.revision;tick();
 check(!lv_obj_is_visible(setupQr)&&find(lv_screen_active(),"Connecting to Wi-Fi..."),"Connecting hides the expired setup QR");
 updates.current.phase=mtg::UpdatePhase::Current;++updates.current.revision;tick();check(find(lv_screen_active(),"FIRMWARE"),"A completed setup returns to firmware status");
 click("Wi-Fi setup");auto cancellations=updates.cancels;click("Back");check(updates.cancels==cancellations+1&&find(lv_screen_active(),"FIRMWARE"),"Setup Back closes the temporary network and returns one level");click("Back");click("Back");
 updates.current.phase=mtg::UpdatePhase::Available;updates.current.latest="0.15.4";updates.current.message="New version ready to install";++updates.current.revision;tick();
 check(!lv_obj_has_state(lv_obj_get_parent(find(lv_screen_active(),"Update")),LV_STATE_DISABLED),"compatible newer release enables Update");
 click("Update");check(find(lv_screen_active(),"Latest 0.15.4"),"update page shows the available version");screenshot("ui-updates.bmp");click("Back");
 updates.current.phase=mtg::UpdatePhase::Current;++updates.current.revision;tick();
 check(lv_obj_has_state(lv_obj_get_parent(find(lv_screen_active(),"Update")),LV_STATE_DISABLED),"Update disables when no newer release exists");
 rotate(100);check(!game.state().active && game.player().life==40,"startup rotary cannot edit game");
 click("New Game");click("SINGLE ARCANA");screenshot("ui-formats.bmp");click("Commander");check(find(lv_screen_active(),"4-Players"),"four players by default");screenshot("ui-setup.bmp");
 rotate(100);check(find(lv_screen_active(),"6-Players"),"setup clamps at six");
 rotate(-100);check(find(lv_screen_active(),"2-Players"),"setup clamps at two");
 click("Back");check(!game.state().active,"setup Back does not start a game");
 click("Commander");click("Confirm");check(game.state().active && game.state().playerCount==4,"confirmed four-player match");
 check(!find(lv_screen_active(),"P1") && find(lv_screen_active(),"P4") && !find(lv_screen_active(),"P5"),"tabs match selected player count");screenshot("ui-home.bmp");
 tick(30);auto idleFlushes=flushCount;tick(50);check(flushCount==idleFlushes,"idle life face must not continuously invalidate/redraw");
 check(!find(lv_screen_active(),"Undo"),"Commander dial has no Undo button");
 auto pixelsBeforeFirstWheel=flushedPixels;
 game.setActionTime(lv_tick_get());game.adjustLife(-1);ui.update();tick(15);
 std::cout<<"First life edit redraw: "<<flushedPixels-pixelsBeforeFirstWheel<<" pixels\n";
 check(flushedPixels-pixelsBeforeFirstWheel<size*size/3,"the first life edit must not repaint the whole face");
 tick(15);auto pixelsBeforeWheel=flushedPixels;
 game.adjustLife(-1);ui.update();tick();check(!find(lv_screen_active(),"Undo -2"),"life edits do not make an Undo button appear");
 auto wheelPixels=flushedPixels-pixelsBeforeWheel;std::cout<<"Steady life edit redraw: "<<wheelPixels<<" pixels\n";
 check(wheelPixels>0&&wheelPixels<size*size/10,"steady life changes must redraw only the changed number");
 checkFullRedrawMatches("steady wheel edit");
 auto pixelsBeforeExpiry=flushedPixels;
 lv_tick_inc(5100);ui.update();tick(15);check(flushedPixels==pixelsBeforeExpiry,"idle history expiry does not redraw the dial");
 for(auto life:{9,10,99,100,1000,-1,0,40}){
  game.adjustLife(life-game.player().life);tick(15);
  checkFullRedrawMatches("life "+std::to_string(life));
 }
 game.startNewGame(4);ui.goHome();tick(30);
 // Regression: the whole top segment must start at the divider, not merely change color there.
 bool strayStroke=false;
 for(int y=82;y<=86;++y)for(int x=174;x<180;++x){auto pixel=pixels[y*size+x];unsigned r=(pixel>>16)&255,g=(pixel>>8)&255,b=pixel&255;if((r>180&&g<110)||(g>150&&r<70&&b<220))strayStroke=true;}
 auto joinPixel=pixels[83*size+180];
 check(!strayStroke&&((joinPixel>>8)&255)>150&&((joinPixel>>16)&255)<70,"top divider meets the actual segment end without a left overhang");
 clickAt(232,190);check(game.player().life==41,"green life region tap adds one");clickAt(128,190);check(game.player().life==40,"red life region tap subtracts one");
 hardware.setTouch({232,190,true});tick(2);tick(45);check(game.player().life==40,"life hold waits one second");
 tick(10);check(game.player().life==45,"first hold beat adds five");tick(50);check(game.player().life==50,"second hold beat adds five");
 hardware.setTouch({232,190,false});tick(5);check(game.player().life==50,"held release does not add a tap");tick(60);check(game.player().life==50,"release stops hold repeats");
 hardware.setTouch({128,190,true});tick(60);hardware.setTouch({128,190,false});tick(5);check(game.player().life==45,"left hold subtracts five");
 hardware.setTouch({128,190,true});tick(5);hardware.togglePower();tick(70);check(game.player().life==45,"power-off cancels life hold");hardware.togglePower();hardware.setTouch({128,190,false});tick();
 click(LV_SYMBOL_SETTINGS);check(find(lv_screen_active(),"End Game")&&!find(lv_screen_active(),"Trackers"),"gear has fourth End Game option and no Trackers button");check(game.player().life==45,"gear does not trigger life tap");click("Back");
 game.reset();ui.goHome();tick();
 clickAt(35,195);check(find(lv_screen_active(),"TREASURES")&&find(lv_screen_active(),"Back"),"treasure tap opens radial picker");click("Back");
 for(int i=0;i<7;++i)clickAt(35,141);
 check(game.player().counters[static_cast<unsigned>(mtg::Counter::Treasure)]==7 && game.player().life==40,"treasures independent of life");screenshot("ui-treasures.bmp");
 clickAt(325,195);check(find(lv_screen_active(),"POISON"),"poison tap opens picker");click("Back");clickAt(325,141);check(game.player().counters[0]==1,"poison shortcut counts");clickAt(325,245);
 rotate(3);check(game.player().life==43,"life rotary");rotate(-1);check(game.player().life==42,"life rotary decrement");
 click("P2");rotate(5);check(game.source(1)->damage==5&&game.player().life==37,"P2 rotary adjusts linked commander damage");
 screenshot("ui-opponent.bmp");click("-");check(game.source(1)->damage==4&&game.player().life==38,"damage correction refunds linked life");
 click("+");click("Life linked: ON / 21");rotate(3);check(game.source(1)->damage==8&&game.player().life==37,"record-only dial mode");
 rotate(-2);check(game.source(1)->damage==6&&game.player().life==37,"record-only correction does not refund life");
 click("Back");click("P3");rotate(2);check(game.source(2)->damage==2&&game.source(1)->damage==6,"opponent tabs isolate sources");
 click("Record only / 21");click("Back");check(find(lv_screen_active(),"\xef\x80\x84"),"radial Back returns to P1");
 game.reset();game.adjustLife(2);tick();
 trackers();click("POISON");rotate(10);
 check(game.poisonWarning(),"poison editor and threshold");screenshot("ui-poison.bmp");
 check(!find(lv_screen_active(),"Undo"),"counter editor has no Undo button");
 ui.undo();tick();check(game.player().counters[0]==0,"simulator Undo shortcut still works while editing a counter");
 ui.redo();tick();check(game.player().counters[0]==10,"counter redo button");
 click("Close");trackers();click("COMMANDER DAMAGE");click("P2 / COMMANDER A");rotate(4);click("Apply 5 damage");
 check(game.source(1)->damage==5&&game.player().life==37,"linked damage receipt");
 click("Also subtract life: ON");rotate(20);click("Apply 21 damage");
 check(game.source(1)->damage==26&&game.player().life==37,"record-only receipt");screenshot("ui-damage.bmp");
 check(!find(lv_screen_active(),"Undo"),"damage editor has no Undo button");
 ui.undo();tick();check(game.source(1)->damage==5&&game.player().life==37,"record-only undo");
 ui.undo();tick();check(game.source(1)->damage==0&&game.player().life==42,"linked receipt atomic undo");
 ui.redo();tick();check(game.source(1)->damage==5&&game.player().life==37,"linked receipt redo");
 click(LV_SYMBOL_LEFT);click("+ Commander source");click("Add source");
 check(game.state().sources.size()==4&&game.state().sources.back().owner==2,"add partner source");
 click("P2 / COMMANDER B");check(find(lv_screen_active(),"RECEIVED  0 / 21"),"partner damage independent");
 click(LV_SYMBOL_LEFT);click(LV_SYMBOL_LEFT);click("YOUR COMMANDERS");click("MY COMMANDER");rotate(2);
 check(game.nextTax(0)==4,"cast count editing");screenshot("ui-casts.bmp");
 click(LV_SYMBOL_LEFT);click("+ Partner / commander");click("MY COMMANDER 2");click("Cast +1");
 check(game.nextTax(1)==2&&game.nextTax(0)==4,"partner tax editor independent");
 click(LV_SYMBOL_LEFT);click(LV_SYMBOL_LEFT);click("DECK TRACKERS");
 click("ENERGY");click("EXPERIENCE");click("RAD");click("STORM");click("CUSTOM");screenshot("ui-profiles.bmp");
 for(unsigned i=1;i<mtg::counterCount;++i)check(game.player().enabled[i],"enable optional counter");
 click(LV_SYMBOL_LEFT);click("ENERGY");rotate(7);check(game.player().counters[1]==7,"energy edit");
 click("Close");trackers();click("STORM");rotate(9);click("New turn / reset");
 check(game.player().counters[4]==0&&game.player().counters[1]==7,"turn reset scope");
 click("Close");trackers();click("CUSTOM");click("Rename");
 for(int i=0;i<6;++i)click("Delete");rotate(4);click("Append character");click("Save");
 check(game.player().customName=="E","knob name editor");
 click("Close");trackers();click("TABLE STATUS");click("MONARCH");click("INITIATIVE");click("CITY'S BLESSING");click("DAY / NIGHT");
 check(game.player().monarch&&game.player().initiative&&game.player().cityBlessing&&game.state().dayNight==mtg::DayNight::Day,"status toggles");screenshot("ui-status.bmp");
 click(LV_SYMBOL_LEFT);click("HISTORY");screenshot("ui-history.bmp");
 check(!find(lv_screen_active(),"Undo"),"history has no Undo button");
 ui.undo();tick();check(game.state().dayNight==mtg::DayNight::Neither,"history undo");click("Redo");check(game.state().dayNight==mtg::DayNight::Day,"history redo");
 ui.goHome();tick();hardware.togglePower();rotate(5);check(game.player().life==37,"power-off rotation ignored");
 hardware.togglePower();rotate(-2);check(game.player().life==35,"power-on rotation works");
 game.reset();ui.goHome();tick();check(game.player().life==40&&game.player().counters[0]==0,"reset refresh");
 ui.showStartup();tick();check(!find(lv_screen_active(),"Continue"),"startup never offers Continue for an active in-memory match");ui.goHome();tick();
 click(LV_SYMBOL_SETTINGS);click("End Game");click("Back");check(game.state().active&&find(lv_screen_active(),"Display"),"cancel End Game returns to gear menu");
 click("End Game");click("End game");check(!game.state().active,"explicitly ended match");
 check(find(lv_screen_active(),"New Game")&&!find(lv_screen_active(),"Continue"),"ended game returns to New Game only");screenshot("ui-ended.bmp");
 click("New Game");click("SINGLE ARCANA");click("Commander");rotate(2);click("Confirm");screenshot("ui-six-players.bmp");check(game.state().playerCount==6&&find(lv_screen_active(),"P6"),"six-player tabs");screenshot("ui-six-players.bmp");
 click(LV_SYMBOL_SETTINGS);click("Display");click("Brightness");rotate(-1000);check(hardware.brightness()==0&&find(lv_screen_active(),"0%"),"brightness minimum");rotate(1000);check(hardware.brightness()==100&&find(lv_screen_active(),"100%"),"brightness maximum");rotate(-35);check(hardware.brightness()==65,"brightness encoder adjustment");click("+");check(hardware.brightness()==66,"brightness plus button");click("-");check(hardware.brightness()==65,"brightness minus button");clickAt(180,122);check(hardware.brightness()>=49&&hardware.brightness()<=51,"brightness touch slider");hardware.setBrightness(65);tick();screenshot("ui-brightness.bmp");click("Back");check(find(lv_screen_active(),"Dim After"),"brightness Back returns one step");click("Back");click("Back");hardware.setBrightness(100);
 auto beforeTools=game.serialize();click(LV_SYMBOL_SETTINGS);screenshot("ui-tools.bmp");click("Flip Coin");check(find(lv_screen_active(),"HEADS"),"heads result from injected randomness");screenshot("ui-coin.bmp");
 click("Flip again");check(find(lv_screen_active(),"TAILS"),"tails result");click("Back");click("Back");
 click(LV_SYMBOL_SETTINGS);click("Roll");check(find(lv_screen_active(),"P2")&&find(lv_screen_active(),"STARTS"),"highest D20 determines starter");screenshot("ui-roll.bmp");click("Back");click("Back");
 check(game.serialize()==beforeTools,"random tools do not mutate match stats");
 game.adjustLife(-5);game.adjustCounter(mtg::Counter::Treasure,7);game.adjustCounter(mtg::Counter::Poison,3);tick();
 click(LV_SYMBOL_SETTINGS);click("New Game");screenshot("ui-reset-confirm.bmp");click("No");check(game.player().life==35&&game.player().counters[6]==7,"No preserves match");
 auto preservedMatch=game.serialize();click("New Game");click("Yes");click("SINGLE ARCANA");click("Commander");click("Back");click("Back");click("Back");check(game.serialize()==preservedMatch&&find(lv_screen_active(),"New Game"),"cancel format setup preserves current match");
 click("New Game");click("Yes");click("SINGLE ARCANA");click("Commander");rotate(2);click("Confirm");check(game.state().playerCount==6&&game.player().life==40&&game.player().counters[6]==0&&game.player().counters[0]==0,"Yes resets current player count and stats");
 game.startNewGame(1);ui.goHome();tick();check(!find(lv_screen_active(),"P1")&&!find(lv_screen_active(),"P2")&&find(lv_screen_active(),LV_SYMBOL_SETTINGS),"solo layout has no opponent tabs");
 game.startNewGame(4);ui.goHome();tick();rotate(-5);rotate(-5);
 check(game.player().life==30&&!find(lv_screen_active(),"Undo -10"),"two -5 rotations update life without a visible Undo control");screenshot("ui-adjustments-home.bmp");
 ui.undo();ui.undo();tick();check(game.player().life==40,"simulator Undo can reverse both rotations");
 rotate(5);tick(251);check(game.player().life==45&&!find(lv_screen_active(),"Undo"),"idle life dial has no Undo control");
 clickAt(35,195);check(find(lv_screen_active(),"ENERGY")&&find(lv_screen_active(),"Back"),"short tap opens left picker without editing a counter");click("ENERGY");
 check(game.state().shortcuts[0]==mtg::Counter::Energy,"left picker changes shortcut");
 clickAt(35,141);clickAt(35,141);clickAt(35,245);check(game.player().counters[1]==1&&game.player().life==45,"left side +/- edit selected energy only");
 clickAt(35,195);click("TREASURES");clickAt(35,195);click("ENERGY");check(game.player().counters[1]==1,"switching shortcuts preserves counts");
 clickAt(325,195);check(find(lv_screen_active(),"SHIELD")&&find(lv_screen_active(),"Back"),"short tap opens right picker");click("SHIELD");
 clickAt(325,141);check(game.player().counters[7]==1&&game.player().counters[1]==1,"right side increments selected shield independently");
 clickAt(325,245);clickAt(325,245);check(game.player().counters[7]==0,"side count does not become negative");
 game.adjustCounter(mtg::Counter::Treasure,7);game.adjustCounter(mtg::Counter::Poison,6);game.adjustCounter(mtg::Counter::Experience,4);game.adjustCounter(mtg::Counter::Spells,5);game.adjustCounter(mtg::Counter::Rad,2);tick();
 clickAt(35,195);check(find(lv_screen_active(),"7")&&find(lv_screen_active(),"6")&&find(lv_screen_active(),"4")&&find(lv_screen_active(),"5")&&find(lv_screen_active(),"2"),"picker contains current counts for all counters");screenshot("ui-picker.bmp");
 click("RAD");clickAt(35,141);check(game.player().counters[3]==3,"rad shortcut edits existing count");
 clickAt(325,195);click("EXPERIENCE");clickAt(325,195);check(find(lv_screen_active(),"EXPERIENCE"),"short tap opens radial selector");click("Back");clickAt(325,141);clickAt(325,141);
 check(game.player().counters[2]==6&&game.state().shortcuts[1]==mtg::Counter::Experience,"radial choice and side controls share counter state");
 screenshot("ui-selected-shortcuts.bmp");
 auto pickerState=game.serialize();clickAt(35,195);clickAt(180,180);check(game.serialize()==pickerState,"central picker Back preserves selection and all stats");
 const mtg::Counter pickerTypes[]{mtg::Counter::Treasure,mtg::Counter::Poison,mtg::Counter::Energy,mtg::Counter::Experience,mtg::Counter::Spells,mtg::Counter::Rad,mtg::Counter::Shield};
 for(unsigned i=0;i<7;++i){clickAt(35,195);double angle=(270+360.0*i/7)*3.141592653589793/180;clickAt(static_cast<int>(180+145*std::cos(angle)),static_cast<int>(180+145*std::sin(angle)));check(game.state().shortcuts[0]==pickerTypes[i],"entire radial counter section selects correct type");}

 game.startNewGame(4);ui.goHome();tick();
 for(int value=0;value<=11;++value) {
  game.adjustLife(value-game.player().life);tick();auto* left=labelAt(lv_screen_active(),128,190);auto* right=labelAt(lv_screen_active(),232,190);
  check(left&&right&&std::string(lv_label_get_text(left))==std::to_string(value/10)&&std::string(lv_label_get_text(right))==std::to_string(value%10),"life uses tens on left and units on right");
  if(value==0)checkDeath("LIFE 0 OR LESS");
  if(value==1)check(find(lv_screen_active(),"\xef\x80\x84"),"heart returns after healing above zero");
 }
 game.adjustLife(7-game.player().life);tick();screenshot("ui-single-digit.bmp");game.adjustLife(-game.player().life);tick();screenshot("ui-defeat-life.bmp");
 game.reset();game.applyCommanderDamage(1,21,false);tick();checkDeath("21 COMMANDER\nDAMAGE");screenshot("ui-defeat-commander.bmp");
 game.reset();game.adjustCounter(mtg::Counter::Poison,10);tick();checkDeath("POISON LIMIT\nREACHED");screenshot("ui-defeat-poison.bmp");
 game.adjustCounter(mtg::Counter::Poison,-1);tick();check(find(lv_screen_active(),"\xef\x80\x84"),"heart returns below poison threshold");
 game.adjustLife(-40);game.adjustCounter(mtg::Counter::Poison,1);game.applyCommanderDamage(1,21,false);tick();checkDeath("LIFE / POISON\n/ CMD");
 for(unsigned players=2;players<=6;++players) {
  game.startNewGame(players);ui.goHome();tick();double span=90.0/(players-1);
  for(unsigned owner=2;owner<=players;++owner) {
   double start=225+(owner-2)*span;
   for(auto point:std::vector<std::pair<double,double>>{{160,start+2},{160,start+span-2},{135,start+span/2}}) {
    double angle=point.second*3.141592653589793/180;
    clickAt(static_cast<int>(std::round(180+point.first*std::cos(angle))),static_cast<int>(std::round(180+point.first*std::sin(angle))));
    check(find(lv_screen_active(),"P"+std::to_string(owner)+" / COMMANDER A"),"entire player wedge responds near its edges");click("Back");
   }
  }
 }
 screenshot("ui-cmd-tabs.bmp");
 game.startNewGame(4);ui.goHome();tick(12);
 std::vector<uint32_t> previousBattery;int previousBand=-1;
 for(unsigned percent: {0u,5u,6u,20u,21u,40u,41u,60u,61u,80u,81u,100u}) {
  hardware.setBattery(percent);tick();
  std::vector<uint32_t> indicator;for(int y=236;y<248;++y)for(int x=166;x<192;++x)indicator.push_back(pixels[y*size+x]);
  int band=percent<=5?0:percent<=20?1:percent<=40?2:percent<=60?3:percent<=80?4:5;
  if(previousBand>=0)check((indicator==previousBattery)==(band==previousBand),"battery renders correct threshold transitions");
  previousBattery=indicator;previousBand=band;
  screenshot(("ui-battery-"+std::to_string(percent)+".bmp").c_str());
 }
 hardware.setBattery(50,true);tick();screenshot("ui-battery-charging.bmp");
 clickAt(180,242);check(game.player().life==41,"battery overlay leaves underlying life touch active");
 hardware.setBattery(75);tick();
 for(auto entry:std::vector<std::pair<const char*,std::int64_t>>{{"Classic",20},{"Brawl",25},{"Limited",20}}){
  game.endGame();ui.showStartup();tick(12);check(find(lv_screen_active(),"LIFE COUNTER")&&!find(lv_screen_active(),"COMMANDER LIFE COUNTER"),"startup title has no Commander prefix");
  click("New Game");click("SINGLE ARCANA");click(entry.first);tick(12);
  check(game.state().active&&game.state().playerCount==2&&game.life(1)==entry.second&&game.life(2)==entry.second&&!find(lv_screen_active(),"Confirm"),"preset starts a two-player game immediately with the correct life");
  check(!find(lv_screen_active(),"Undo")&&!find(lv_screen_active(),LV_SYMBOL_UP)&&!find(lv_screen_active(),LV_SYMBOL_DOWN),"duel dial has neither Undo nor swipe arrows");
  screenshot((std::string("ui-")+entry.first+"-home.bmp").c_str());
  auto* p1=find(lv_screen_active(),"P1");auto* p2=find(lv_screen_active(),"P2");
  check(p1&&p2&&lv_obj_get_y(p1)>180&&lv_obj_get_y(p2)<180&&lv_obj_get_style_transform_rotation(p2,0)==1800,"split dial faces players at opposite ends");
  clickAt(180,107);check(game.life(2)==entry.second,"tapping a half selects it without editing life");
  hardware.setTouch({180,125,true});tick(5);hardware.setTouch({180,89,true});tick(55);
  check(game.life(2)==entry.second-3&&game.life(1)==entry.second&&!find(lv_screen_active(),"NORTH COLOUR"),"north swipe lowers life and a pause after moving does not open the palette");
  hardware.setTouch({180,89,false});tick(5);
  swipe(230,206,158,230);check(game.life(1)==entry.second+4&&game.life(2)==entry.second-3,"south drag retains the original player when crossing the divider");
  rotate(-1);check(game.life(1)==entry.second+3,"wheel edits the selected half");
  click(LV_SYMBOL_SETTINGS);check(!find(lv_screen_active(),"Watch Face")&&find(lv_screen_active(),"Trackers"),"duel gear keeps trackers and omits Watch Face");
  click("Trackers");check(find(lv_screen_active(),"POISON"),"duel keeps access to the poison tracker");click(LV_SYMBOL_LEFT);
  check(game.life(1)==entry.second+3&&game.life(2)==entry.second-3,"duel life persists through settings");
  game.reset();tick();check(game.life(2)==entry.second&&game.player().life==entry.second,"reset restores both starting life totals");
 }
 tick(12);
 auto duelBackground=[&](int y){return pixels[y*size+70]&0xffffff;};
 auto southDefault=duelBackground(260);
 auto northDefault=duelBackground(100);
 hardware.setTouch({180,107,true});tick(45);check(!find(lv_screen_active(),"NORTH COLOUR"),"palette waits a full second");
 tick(10);check(find(lv_screen_active(),"NORTH COLOUR"),"holding the northern score opens its palette");
 for(const char* color:{"Teal","Purple","Blue","Green","Red","Amber","Pink","Slate"})check(find(lv_screen_active(),color),"palette contains all eight colours");
 screenshot("ui-duel-colours.bmp");
 hardware.setTouch({180,70,true});tick(10);hardware.setTouch({180,70,false});tick(5);
 check(find(lv_screen_active(),"NORTH COLOUR"),"the gesture that opened the palette cannot pick a colour");
 click("Blue");tick(12);
 check(!find(lv_screen_active(),"NORTH COLOUR"),"choosing Blue returns to the life dial");
 auto northBlue=duelBackground(100);
 check(northBlue!=northDefault,"choosing Blue changes the north background");
 check(duelBackground(260)==southDefault,"choosing a north colour preserves the south background");
 hardware.setTouch({180,253,true});tick(55);hardware.setTouch({180,253,false});tick(5);
 check(find(lv_screen_active(),"SOUTH COLOUR"),"holding the southern score opens its palette");
 click("Amber");tick(12);
 check(!find(lv_screen_active(),"SOUTH COLOUR")&&duelBackground(260)!=southDefault&&duelBackground(100)==northBlue,"south palette updates its background independently");
 check(game.life(1)==20&&game.life(2)==20,"opening and applying duel colours leaves life intact");
 screenshot("ui-duel-custom-colours.bmp");
 game.startNewGame(3,mtg::GameFormat::Classic);ui.goHome();tick(12);
 click("P2");check(find(lv_screen_active(),"P2 / LIFE"),"larger Classic tables retain separate opponent menus");
 rotate(-3);click("+");check(game.life(2)==18&&game.life(1)==20,"larger Classic tables still edit opponent life independently");click("Back");
 game.endGame();ui.showStartup();tick();click("New Game");click("SINGLE ARCANA");click("2HG");check(find(lv_screen_active(),"2 Teams / 4P"),"2HG shows team setup");rotate(100);check(find(lv_screen_active(),"6 Teams / 12P"),"team setup clamps at six teams");rotate(-100);check(find(lv_screen_active(),"2 Teams / 4P"),"team setup clamps at two teams");click("Confirm");tick(12);
 check(game.state().playerCount==4&&game.state().poisonLimit==15&&!find(lv_screen_active(),"P2")&&find(lv_screen_active(),"P3")&&find(lv_screen_active(),"P4"),"2HG has fixed teams and enemy-only tabs");
 game.adjustPlayerLife(2,-3);tick();check(game.player().life==37&&game.life(2)==37,"teammates share life");
 click("P3");check(find(lv_screen_active(),"P3 / CMD"),"2HG retains commander damage");rotate(4);check(game.player().life==33&&game.life(2)==33,"2HG linked damage reduces shared life");click("To P1");check(find(lv_screen_active(),"To P2"),"2HG switches the commander damage recipient");rotate(2);check(game.source(1)->damage==4&&game.source(2)->damage==2&&game.life(1)==31&&game.life(2)==31,"2HG damage kept separate by recipient while sharing life");screenshot("ui-2HG-opponent.bmp");click("Back");
 game.adjustCounter(mtg::Counter::Poison,14);check(!game.poisonWarning(),"2HG survives fourteen poison");game.adjustCounter(mtg::Counter::Poison,1);check(game.poisonWarning(),"2HG poison threshold fifteen");
 game.endGame();ui.showStartup();tick();click("New Game");click("SINGLE ARCANA");click("2HG");click("+");check(find(lv_screen_active(),"3 Teams / 6P"),"team plus adds two players");rotate(3);check(find(lv_screen_active(),"6 Teams / 12P"),"six-team setup");screenshot("ui-6-teams-setup.bmp");click("Confirm");tick(12);
 check(game.state().playerCount==12&&find(lv_screen_active(),"P12"),"twelve-player game includes last enemy tile");screenshot("ui-6-teams-home.bmp");
 for(unsigned owner=3;owner<=12;++owner){double angle=(210+(owner-3+0.5)*12)*3.141592653589793/180;clickAt(static_cast<int>(std::round(180+160*std::cos(angle))),static_cast<int>(std::round(180+160*std::sin(angle))));check(find(lv_screen_active(),"P"+std::to_string(owner)+" / CMD"),"all ten enemy tiles open their own radial menu");click("Back");}
 game.adjustPlayerLife(12,-5);check(game.life(11)==35&&game.life(12)==35,"sixth team shares independent life");ui.goHome();tick();check(game.state().playerCount==12&&find(lv_screen_active(),"P12"),"six teams remain available in the active match");
 random.values={1,2,3,4,5,20};random.index=0;click(LV_SYMBOL_SETTINGS);click("Roll");check(find(lv_screen_active(),"T6"),"starter roll supports all six teams");screenshot("ui-6-teams-roll.bmp");click("Back");click("Back");
 game.startNewGame(4);ui.goHome();tick(12);
 ui.openTrackers();ui.update();lv_obj_update_layout(lv_screen_active());auto* transitionTitle=find(lv_screen_active(),"TRACKERS");
 auto* cover=lv_obj_get_child(device,-1);
 check(transitionTitle&&lv_obj_get_style_opa(transitionTitle,0)==255&&lv_obj_get_style_bg_opa(cover,0)==255,"navigation starts behind one opaque cover without widget alpha layers");
 check(lv_obj_get_style_opa(lv_obj_get_child(lv_screen_active(),0),0)==255,"outer ring stays opaque during transition");
 tick(4);auto midway=lv_obj_get_style_bg_opa(cover,0);check(midway>0&&midway<255,"cover fades through intermediate opacity");
 tick(8);check(lv_obj_get_style_opa(transitionTitle,0)==255&&lv_obj_get_child(device,-1)!=cover,"transition finishes and removes its cover");
 game.adjustLife(1);tick();transitionTitle=find(lv_screen_active(),"TRACKERS");check(transitionTitle&&lv_obj_get_style_opa(transitionTitle,0)==255,"stat refresh does not trigger a transition");
 ui.goHome();tick(12);auto* heart=find(lv_screen_active(),"\xef\x80\x84");game.adjustLife(1);tick();check(heart&&lv_obj_get_style_opa(heart,0)==255,"life adjustments remain instant");
 ui.openTrackers();ui.update();ui.goHome();tick(12);heart=find(lv_screen_active(),"\xef\x80\x84");check(heart&&lv_obj_get_style_opa(heart,0)==255,"rapid navigation cancels the previous transition");
 ui.openTrackers();ui.update();hardware.togglePower();ui.update();lv_obj_update_layout(lv_screen_active());transitionTitle=find(lv_screen_active(),"TRACKERS");check(transitionTitle&&lv_obj_get_style_opa(transitionTitle,0)==255,"power off cancels the transition");hardware.togglePower();
 ProfileMemory profileMemory;mtg::DeviceProfile identity(&profileMemory);UIWire wire;mtg::Multiplayer networking(game,identity,wire);
 game.endGame();mtg::AppUI multiUI(game,hardware,device,random,&identity,&networking);app=&multiUI;tick(12);
 click("New Game");screenshot("ui-arcana-mode.bmp");click("MULTI ARCANA");
 for(char character:std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZ")){click(std::string(1,character));auto* entered=labelAt(lv_screen_active(),180,96);check(entered&&std::string(lv_label_get_text(entered))==std::string(1,character),"all curved letter keys are reachable");click("DEL");}
 click("123");for(char character:std::string("0123456789-_")){click(std::string(1,character));auto* entered=labelAt(lv_screen_active(),180,96);check(entered&&std::string(lv_label_get_text(entered))==std::string(1,character),"all curved symbol keys are reachable");click("DEL");}screenshot("ui-name-symbol-keyboard.bmp");click("ABC");
 click("A");click("SP");click("B");check(find(lv_screen_active(),"A B"),"curved space key inserts a space");click("DEL");click("DEL");click("DEL");
 for(const char* key:{"A","L","I","C","E"})click(key);check(find(lv_screen_active(),"ALICE"),"name keyboard composes a name");screenshot("ui-name-keyboard.bmp");auto* changeLabel=find(lv_screen_active(),"CHANGE");lv_area_t changeArea;lv_obj_get_coords(lv_obj_get_parent(changeLabel),&changeArea);check(changeArea.y1>=300&&changeArea.y2<335,"CHANGE is an inset bottom button");auto* backLabel=find(lv_screen_active(),"Back");lv_area_t backArea;lv_obj_get_coords(lv_obj_get_parent(backLabel),&backArea);check(backArea.y1==136&&backArea.y2==223,"Back remains centered in its original circle");check(!find(lv_screen_active(),"YOUR NAME"),"OK replaces the old name heading");click("CHANGE");check(find(lv_screen_active(),"Enter your name")&&identity.name().empty(),"CHANGE clears only the unsaved draft");for(const char* key:{"A","L","I","C","E"})click(key);click("OK");check(find(lv_screen_active(),"Host"),"top OK confirms the name");
 mtg::DeviceProfile rebooted(&profileMemory);check(rebooted.load()&&rebooted.name()=="ALICE"&&rebooted.id()==identity.id(),"saved name survives a new profile reader");screenshot("ui-host-join.bmp");click("Connection");check(find(lv_screen_active(),"Bluetooth")&&find(lv_screen_active(),"Wi-Fi"),"connection menu offers both radios");screenshot("ui-connection.bmp");click("Wi-Fi");check(identity.radio()==mtg::PeerRadio::Wifi&&find(lv_screen_active(),"Host"),"Wi-Fi choice is saved and returns to host/join");click("Connection");click("Back");check(identity.radio()==mtg::PeerRadio::Wifi,"Back leaves connection preference unchanged");click("Connection");click("Bluetooth");check(identity.radio()==mtg::PeerRadio::Bluetooth,"Bluetooth can be selected again");click("Join");check(find(lv_screen_active(),"Refresh"),"join opens discovery screen");
 using Json=nlohmann::json;const std::string bobId(32,'b');
 wire.incoming.push_back({"remote",Json{{"v",1},{"t","advert"},{"game","bob-game"},{"name","BOB"},{"format",0},{"capacity",4},{"joined",1},{"started",false}}.dump()});tick(12);check(find(lv_screen_active(),"BOB"),"host name appears in browser");screenshot("ui-discovered-games.bmp");click("BOB");
 auto networkState=[&](unsigned seq,bool started,int bobLife){return Json{{"v",1},{"t","state"},{"game","bob-game"},{"seq",seq},{"format",0},{"capacity",4},{"started",started},{"members",Json::array({Json{{"id",bobId},{"name","BOB"},{"seat",1},{"life",bobLife},{"counters",std::array<int,8>{}},{"ack",0},{"online",true}},Json{{"id",identity.id()},{"name","ALICE"},{"seat",2},{"life",40},{"counters",std::array<int,8>{}},{"ack",0},{"online",true}}})}}.dump();};
 wire.incoming.push_back({"remote",networkState(1,false,40)});tick(12);check(find(lv_screen_active(),"Waiting"),"joined guest waits for host start");screenshot("ui-network-lobby.bmp");
 wire.incoming.push_back({"remote",networkState(2,true,40)});tick(12);check(find(lv_screen_active(),"BOB")&&!find(lv_screen_active(),"P2"),"registered name replaces player number");auto* ownName=labelAt(lv_screen_active(),180,112);check(ownName&&std::string(lv_label_get_text(ownName))=="ALICE","own saved name appears above the upper icon in Multi");screenshot("ui-multi-home.bmp");
 click("BOB");check(find(lv_screen_active(),"Synced"),"remote player life is read-only");rotate(5);check(game.player().life==40&&networking.opponents()[0].life==40,"guest cannot edit another player's life");
 wire.incoming.push_back({"remote",networkState(3,true,32)});tick(12);check(find(lv_screen_active(),"32"),"remote life refreshes in player menu");screenshot("ui-multi-opponent.bmp");click("Back");
 click(LV_SYMBOL_SETTINGS);click("New Game");click("Yes");click("SINGLE ARCANA");click("Commander");click("Confirm");check(identity.name()=="ALICE"&&!networking.attached(),"new single game preserves identity and leaves network");
 click(LV_SYMBOL_SETTINGS);click("New Game");click("Yes");click("MULTI ARCANA");check(find(lv_screen_active(),"ALICE"),"name entry remembers saved name");click("CHANGE");check(identity.name()=="ALICE","CHANGE preserves the previously saved name");for(const char* key:{"A","L","I","C","E"})click(key);click("OK");click("Host");click("Classic");check(networking.hosting()&&networking.capacity()==2&&find(lv_screen_active(),"Start game")&&!find(lv_screen_active(),"Confirm"),"duel host skips player setup and opens a two-seat lobby");click("Start game");check(networking.started()&&find(lv_screen_active(),"ALICE")&&find(lv_screen_active(),"P2"),"duel host starts with one device and displays both seats");
 hardware.setTouch({180,253,true});tick(55);hardware.setTouch({180,253,false});tick(5);click("Green");
 mtg::DeviceProfile colorRestart(&profileMemory);check(colorRestart.load()&&colorRestart.duelColors()==std::array<unsigned,2>{3,1},"duel side colours survive a profile reload");
 swipe(180,95,107,180);check(networking.opponents()[0].life==21&&game.player().life==20,"duel host can swipe for a player without an Arcana");screenshot("ui-open-network-slot.bmp");
 wire.incoming.push_back({"visitor",Json{{"v",1},{"t","find"}}.dump()});tick();std::string hostedId;for(const auto& packet:wire.sent){auto value=Json::parse(packet.data);if(value["t"]=="advert")hostedId=value["game"].get<std::string>();}check(!hostedId.empty(),"host advertises its lobby");
 wire.incoming.push_back({"guest",Json{{"v",1},{"t","join"},{"game",hostedId},{"id",std::string(32,'c')},{"name","CAROL"}}.dump()});tick(12);check(find(lv_screen_active(),"CAROL")&&!find(lv_screen_active(),"P2")&&game.player().life==20&&networking.opponents()[0].life==21,"late join replaces the placeholder while preserving tracked HP");screenshot("ui-late-joined-player.bmp");
 for(unsigned design=1;design<mtg::faceDesigns.size();++design){multiUI.setFaceDesign(design);tick(15);check(find(lv_screen_active(),"ALICE")&&find(lv_screen_active(),"CAROL"),"each face keeps the own multiplayer name and named opponents");check(multiUI.faceControlsFit(),"all multiplayer controls fit inside the circle without overlapping");}
 networking.leave();
 for(unsigned design=1;design<mtg::faceDesigns.size();++design){
  std::cout<<"Checking face "<<design<<": "<<mtg::faceDesigns[design].name<<'\n';
  game.startNewGame(4);multiUI.setFaceDesign(design);tick(18);
  auto layout=multiUI.faceLayoutGeometry();auto lifeTargets=layout.lifeTargets();auto tap=[&](mtg::FaceRect r){clickAt(r.cx(),r.cy());};auto plus=lifeTargets[1],minus=lifeTargets[0];
  check(multiUI.faceControlsFit(),"every complete control must fit inside the circular display without overlapping other controls");
  check(game.player().life==40&&find(lv_screen_active(),"P2"),"each face keeps life and opponent tabs");
  tap(plus);check(game.player().life==41,"each face keeps its increase-life tap region");tap(minus);check(game.player().life==40,"each face keeps its decrease-life tap region");
  rotate(2);check(game.player().life==42,"each face keeps rotary life adjustment");hardware.setTouch({plus.cx(),plus.cy(),true});tick(35);check(game.player().life==42,"life hold waits its full one-second beat");hardware.setTouch({plus.cx(),plus.cy(),false});tick(5);check(game.player().life==43,"a release before one second still counts as a tap");
  hardware.setTouch({plus.cx(),plus.cy(),true});tick(55);hardware.setTouch({plus.cx(),plus.cy(),false});tick(5);check(game.player().life==48,"each face keeps hold-to-add-five");
  auto treasure=game.player().counters[static_cast<unsigned>(mtg::Counter::Treasure)];tap(layout.counters[0].plus);check(game.player().counters[static_cast<unsigned>(mtg::Counter::Treasure)]==treasure+1,"each face keeps first counter increment");tap(layout.counters[0].minus);check(game.player().counters[static_cast<unsigned>(mtg::Counter::Treasure)]==treasure,"each face keeps first counter decrement");
  tap(layout.counters[1].plus);check(game.player().counters[static_cast<unsigned>(mtg::Counter::Poison)]==1,"each face keeps second counter increment");tap(layout.counters[1].minus);check(game.player().counters[static_cast<unsigned>(mtg::Counter::Poison)]==0,"each face keeps second counter decrement");
  auto beforeSwitch=game.serialize();multiUI.setFaceDesign(design);tick(15);check(game.serialize()==beforeSwitch,"changing a face does not change any match state");
  tap(layout.counters[0].icon);check(find(lv_screen_active(),"ENERGY"),"each face opens the counter picker");click("ENERGY");check(game.state().shortcuts[0]==mtg::Counter::Energy,"each face can replace its selected counter");
  click(LV_SYMBOL_SETTINGS);check(find(lv_screen_active(),"Flip Coin")&&find(lv_screen_active(),"Display"),"each face keeps the full gear menu");click("Back");
  click("P2");check(find(lv_screen_active(),"P2 / CMD"),"each face opens opponent commander damage");click("Back");
  check(!find(lv_screen_active(),"Undo"),"every Commander face omits the Undo button");
  game.adjustLife(-game.player().life);tick(15);check(find(lv_screen_active(),"\xef\x95\x8c")&&find(lv_screen_active(),"LIFE 0 OR LESS"),"each face keeps the skull and lethal reason");
  game.startNewGame(4);multiUI.goHome();tick(18);screenshot(("ui-face-"+std::to_string(design)+".bmp").c_str());
  if(design==11){
   for(int target:{41,39,100,9,0,40}){game.setActionTime(lv_tick_get());game.adjustLife(target-game.player().life);tick(20);checkFullRedrawMatches("mana stained-glass life "+std::to_string(target),3);}
   tick(270);checkFullRedrawMatches("mana idle dial",3);auto idleFrames=flushCount;tick(50);check(flushCount==idleFrames,"mana artwork must not animate or redraw while idle");
  }
  if(mtg::redesignedFace(design))for(unsigned players:{2u,6u,12u}){game.startNewGame(players,players==12?mtg::GameFormat::TwoHeadedGiant:mtg::GameFormat::Commander);multiUI.goHome();tick(18);check(multiUI.faceControlsFit(),"controls and player tiles must remain complete at every table size");if(players==12){check(find(lv_screen_active(),"P12"),"largest tables keep every opponent accessible");click("P12");check(find(lv_screen_active(),"P12 / CMD"),"last large-table player remains clickable");click("Back");}}
 }
 multiUI.setFaceDesign(0);tick(15);
 // Use the real settings path rather than the studio-only shortcut.
 game.startNewGame(4);multiUI.goHome();tick(15);auto matchBeforeStyle=game.serialize();
 click(LV_SYMBOL_SETTINGS);click("Watch Face");check(find(lv_screen_active(),"Original")&&find(lv_screen_active(),"Neon Circuit"),"watch-face menu first page");screenshot("ui-watch-faces.bmp");
 click("Next");check(find(lv_screen_active(),"Citrus Relay")&&find(lv_screen_active(),"Prism"),"watch-face menu second page");
 click("Next");check(find(lv_screen_active(),"Ember Forge")&&find(lv_screen_active(),"Mana Confluence"),"watch-face menu third page");
 click("Mana Confluence");check(multiUI.faceDesign()==11&&game.serialize()==matchBeforeStyle,"mana face can be selected without changing the match");
 click(LV_SYMBOL_SETTINGS);click("Watch Face");click("Next");
 check(find(lv_screen_active(),"After Dark")&&find(lv_screen_active(),"Cinder & Hex"),"illustrated faces have their own fourth page");
 click("After Dark");check(multiUI.faceDesign()==mtg::afterDarkFace&&game.serialize()==matchBeforeStyle,"After Dark selection preserves the match");
 click(LV_SYMBOL_SETTINGS);click("Watch Face");click("Cinder & Hex");
 mtg::DeviceProfile illustratedReboot(&profileMemory);
 check(multiUI.faceDesign()==mtg::cinderHexFace&&illustratedReboot.load()&&illustratedReboot.faceDesign()==mtg::cinderHexFace&&game.serialize()==matchBeforeStyle,"illustrated faces save their selection without changing the match");
 click(LV_SYMBOL_SETTINGS);click("Watch Face");click("Previous");click("Previous");click("Prism");
 check(multiUI.faceDesign()==7&&identity.faceDesign()==7&&game.serialize()==matchBeforeStyle,"selecting a face saves preference without changing match or Undo");
 click(LV_SYMBOL_SETTINGS);click("Display");click("Brightness");auto savesBeforeBrightness=profileMemory.saves;rotate(-1);rotate(-1);rotate(35-static_cast<int>(hardware.brightness()));check(profileMemory.saves==savesBeforeBrightness,"brightness wheel adjustments do not write at every step");tick(50);check(profileMemory.saves==savesBeforeBrightness+1,"settled brightness is saved exactly once");check(identity.brightness()==35,"brightness persists after adjustment settles");click("Back");click("Back");click("Back");
 mtg::DeviceProfile appearanceReboot(&profileMemory);check(appearanceReboot.load()&&appearanceReboot.name()=="ALICE"&&appearanceReboot.faceDesign()==7&&appearanceReboot.brightness()==35&&appearanceReboot.duelColors()==std::array<unsigned,2>{3,1},"profile reader restores name, face, brightness and duel colours together");
 hardware.setBrightness(100);mtg::AppUI rebootUI(game,hardware,device,random,&appearanceReboot);app=&rebootUI;tick(15);check(rebootUI.faceDesign()==7&&hardware.brightness()==35,"UI startup applies saved face and brightness");rebootUI.goHome();tick(15);check(rebootUI.faceControlsFit(),"restored face builds correctly");
 click(LV_SYMBOL_SETTINGS);click("Display");click("Brightness");rotate(-35);click("Back");check(appearanceReboot.brightness()==0,"leaving brightness immediately saves even zero percent");
 click("Back");auto darkLife=game.player().life;rotate(1);check(hardware.brightness()==10&&game.player().life==darkLife,"clockwise rotation recovers zero brightness without editing life");
 rebootUI.goHome();hardware.setBrightness(50);tick(15);
 click(LV_SYMBOL_SETTINGS);click("Display");check(find(lv_screen_active(),"Life Only: OFF")&&find(lv_screen_active(),"Wake Protection: OFF"),"both new options default off");screenshot("ui-display-settings.bmp");
 click("Life Only: OFF");check(appearanceReboot.displaySettings().lifeOnly,"Life Only toggle is saved");
 click("Dim After");check(find(lv_screen_active(),"5 sec"),"default idle delay is five seconds");rotate(2);click("Back");check(appearanceReboot.displaySettings().dimAfterSeconds==7,"custom idle delay saved on Back");
 click("Idle Brightness");rotate(-7);click("Back");check(appearanceReboot.displaySettings().idleBrightness==3,"idle brightness saved on Back");click("Back");click("Back");
 mtg::DeviceProfile displayReboot(&profileMemory);check(displayReboot.load()&&displayReboot.displaySettings()==appearanceReboot.displaySettings(),"display menu choices survive restart");
 for(unsigned design=0;design<mtg::faceDesigns.size();++design){
  rebootUI.setFaceDesign(design);tick(15);hardware.setBrightness(5);tick(360);
  check(rebootUI.lifeOnlyIdle()&&hardware.outputBrightness()==3,"every watch face enters Life Only even at low manual brightness");
  check(!find(lv_screen_active(),LV_SYMBOL_SETTINGS)&&!find(lv_screen_active(),"Undo"),"Life Only contains no hidden menus or icons");
  for(int y=0;y<size;++y)for(int x=0;x<size;++x)if(y<116||y>=244||x<34||x>=326)check((pixels[y*size+x]&0xffffff)==0,"Life Only clears all pixels outside the central number");
  auto idleFlushes=flushCount;tick(30);check(flushCount==idleFlushes,"Life Only does not redraw continuously while unchanged");
  auto life=game.player().life;clickAt(245,180);check(game.player().life==life+1&&!rebootUI.lifeOnlyIdle(),"first unprotected right tap wakes and increases life exactly once on every face");
  hardware.setBrightness(5);tick(360);life=game.player().life;clickAt(115,180);check(game.player().life==life-1&&!rebootUI.lifeOnlyIdle(),"first unprotected left tap wakes and decreases life exactly once on every face");
 }
 rebootUI.setFaceDesign(11);tick(15);hardware.setBrightness(5);tick(360);screenshot("ui-life-only.bmp");
 auto idleLife=game.player().life;game.adjustLife(-3);tick();check(rebootUI.lifeOnlyIdle()&&find(lv_screen_active(),std::to_string(idleLife-3)),"remote/game-state life changes update minimal display without waking");
 rotate(3);check(game.player().life==idleLife&&!rebootUI.lifeOnlyIdle(),"unprotected wake rotation applies every encoder step");
 hardware.setBrightness(5);tick(360);idleLife=game.player().life;hardware.setTouch({245,180,true});tick(105);hardware.setTouch({245,180,false});tick(6);check(game.player().life==idleLife+10&&!rebootUI.lifeOnlyIdle(),"holding a wake touch repeats five life per second with no release click");
 hardware.setBrightness(50);click(LV_SYMBOL_SETTINGS);click("Display");click("Wake Protection: OFF");check(appearanceReboot.displaySettings().wakeProtection,"wake protection toggle saved");click("Back");click("Back");
 hardware.setBrightness(5);tick(360);idleLife=game.player().life;clickAt(245,180);check(game.player().life==idleLife&&!rebootUI.lifeOnlyIdle(),"protected first tap wakes without editing at low brightness");
 clickAt(245,180);check(game.player().life==idleLife+1,"next tap after protected wake works normally");
 hardware.setBrightness(5);tick(360);idleLife=game.player().life;rotate(2);check(game.player().life==idleLife&&!rebootUI.lifeOnlyIdle(),"protected first wheel burst only wakes");tick(20);rotate(1);check(game.player().life==idleLife+1,"later independent wheel gesture edits normally");
 // Match the board's deferred wheel filtering and exercise both protected
 // input types across every renderer, including slow full-face restoration.
 for(unsigned design=0;design<mtg::faceDesigns.size();++design){
  rebootUI.setFaceDesign(design);tick(15);hardware.setBrightness(design%2?70:5);tick(360);
  auto protectedState=game.serialize();clickAt(245,180);
  check(game.serialize()==protectedState&&!rebootUI.lifeOnlyIdle()&&find(lv_screen_active(),LV_SYMBOL_SETTINGS),"every face consumes the protected wake tap without opening a menu");
  auto life=game.player().life;rotate(1);check(game.player().life==life+1,"a separate wheel action works after a protected tap");
  hardware.setBrightness(design%2?70:5);tick(360);protectedState=game.serialize();
  hardware.setTouch({245,180,true});tick(130);hardware.setTouch({245,180,false});tick(6);
  check(game.serialize()==protectedState&&!rebootUI.lifeOnlyIdle(),"every face consumes the entire held wake touch and its release");
  hardware.setBrightness(design%2?70:5);tick(360);life=game.player().life;rotate(1);
  check(game.player().life==life&&!rebootUI.lifeOnlyIdle(),"protected wheel wake starts before redraw backlog on every face");
  lv_tick_inc(80);hardware.updateIdle(lv_tick_get());hardware.rotate(1);
  lv_tick_inc(80);hardware.updateIdle(lv_tick_get());hardware.rotate(1);
  lv_tick_inc(400);tick();
  check(game.player().life==life,"wake wheel pulses queued during the Life Only redraw remain protected on every face");
  tick(20);rotate(-1);check(game.player().life==life-1,"a fresh gesture after redraw protection applies exactly once");
  hardware.setBrightness(5);tick(360);life=game.player().life;hardware.rotate(1);hardware.rotate(-1);tick();
  check(game.player().life==life&&!rebootUI.lifeOnlyIdle(),"net-zero physical wheel activity still wakes the minimal face safely");
 }
 game.startNewGame(2,mtg::GameFormat::Limited);game.adjustPlayerLife(2,-1);rebootUI.goHome();tick(12);
 hardware.setBrightness(5);tick(360);
 check(rebootUI.lifeOnlyIdle()&&find(lv_screen_active(),"20")&&find(lv_screen_active(),"19")&&!find(lv_screen_active(),LV_SYMBOL_SETTINGS),"duel Life Only displays both totals on black");
 swipe(180,89,125,180);check(game.life(2)==19&&!rebootUI.lifeOnlyIdle(),"duel wake protection consumes the whole first swipe");
 swipe(180,89,125,180);check(game.life(2)==22&&game.life(1)==20,"the next duel swipe adjusts the selected player's score");
 game.startNewGame(4);rebootUI.goHome();tick(12);
 hardware.setBrightness(50);click(LV_SYMBOL_SETTINGS);click("Display");click("Dim After");rotate(-1000);check(find(lv_screen_active(),"Never"),"zero idle delay is displayed as Never");click("Back");click("Back");click("Back");tick(800);check(!hardware.idle()&&!rebootUI.lifeOnlyIdle(),"Never keeps normal face active");
 {
  // Device autosave / Resume after reset, and the low-battery multiplayer warning.
  ProfileMemory saved;game.endGame();hardware.setBattery(75);
  mtg::AppUI saveUI(game,hardware,device,random);app=&saveUI;saveUI.setMatchStorage(&saved);saveUI.showStartup();tick(5);
  check(!saveUI.canResume()&&!find(lv_screen_active(),"Resume Game")&&find(lv_screen_active(),"New Game"),"without a saved match the start screen is unchanged");
  game.startNewGame(2,mtg::GameFormat::Classic);saveUI.goHome();tick(5);game.setActionTime(lv_tick_get());game.adjustLife(-3);
  tick(50);check(saved.saves==0,"autosave waits about two seconds after the last change");
  tick(60);check(saved.saves==1&&!saved.value.empty(),"the active match is autosaved");
  auto savesAfterEdit=saved.saves;tick(200);check(saved.saves==savesAfterEdit,"an unchanged match is not rewritten");
  mtg::GameState afterReset;mtg::AppUI resumeUI(afterReset,hardware,device,random);app=&resumeUI;resumeUI.setMatchStorage(&saved);resumeUI.showStartup();tick(5);
  check(resumeUI.canResume()&&find(lv_screen_active(),"Resume Game")&&find(lv_screen_active(),"New Game")&&find(lv_screen_active(),"Update")&&find(lv_screen_active(),"About"),"after a reset the start screen offers Resume Game");
  screenshot("ui-startup-resume.bmp");
  click("Resume Game");check(afterReset.state().active&&afterReset.player().life==17&&afterReset.state().format==mtg::GameFormat::Classic&&afterReset.state().playerCount==2&&!resumeUI.canResume(),"Resume restores the saved match");
  afterReset.endGame();tick(110);check(saved.value.empty(),"ending the match clears the saved game");
  mtg::GameState cleanBoot;mtg::AppUI cleanUI(cleanBoot,hardware,device,random);app=&cleanUI;cleanUI.setMatchStorage(&saved);cleanUI.showStartup();tick(5);check(!cleanUI.canResume()&&!find(lv_screen_active(),"Resume Game"),"an ended match is not offered again");
  ProfileMemory damaged;damaged.value="{not json";mtg::AppUI damagedUI(cleanBoot,hardware,device,random);app=&damagedUI;damagedUI.setMatchStorage(&damaged);damagedUI.showStartup();tick(5);check(!damagedUI.canResume(),"unreadable saved data is ignored instead of offered");
  hardware.setBattery(4);click("New Game");tick(5);check(find(lv_screen_active(),"MULTI ARCANA"),"New Game opens Single/Multi selection");
  click("MULTI ARCANA");check(find(lv_screen_active(),"BATTERY BELOW 5%\nTAP AGAIN"),"multiplayer below 5% battery shows a warning first");
  screenshot("ui-multiplayer-low-battery.bmp");
  click("BATTERY BELOW 5%\nTAP AGAIN");check(!find(lv_screen_active(),"MULTI ARCANA")&&!find(lv_screen_active(),"SINGLE ARCANA"),"a second tap continues to multiplayer setup");
  hardware.setBattery(50);cleanBoot.endGame();damagedUI.showStartup();tick(5);click("New Game");tick(5);click("MULTI ARCANA");check(!find(lv_screen_active(),"MULTI ARCANA")&&!find(lv_screen_active(),"BATTERY BELOW 5%\nTAP AGAIN"),"with enough battery multiplayer opens directly");
  hardware.setBattery(75);
  mtg::GameState standalone;mtg::AppUI standaloneUI(standalone,hardware,device,random);app=&standaloneUI;standaloneUI.showStartup();tick(5);
  check(!find(lv_screen_active(),"Apps"),"standalone ARCANA has no Apps button");
  bool exited=false;ProfileMemory launcherSave;
  {mtg::GameState g;g.startNewGame(4);g.adjustLife(-2);launcherSave.value=g.serializeSnapshot();}
  mtg::GameState launched;mtg::AppUI launchedUI(launched,hardware,device,random);app=&launchedUI;launchedUI.setMatchStorage(&launcherSave);launchedUI.setExitHandler([&]{exited=true;});launchedUI.showStartup();tick(5);
  check(find(lv_screen_active(),"Apps")&&find(lv_screen_active(),"Resume Game")&&find(lv_screen_active(),"New Game")&&find(lv_screen_active(),"Update")&&find(lv_screen_active(),"About"),"inside a launcher the start screen adds Apps");
  screenshot("ui-startup-launcher.bmp");
  click("Apps");check(exited&&!launched.state().active,"Apps returns to the launcher");
  // Replacement home face (used by the MLC launcher firmware).
  struct StubFace final:mtg::IHomeFace{
   int builds=0,ticks=0;std::int64_t rotated=0;bool claim=false;mtg::HomeFaceHost* host=nullptr;
   void build(lv_obj_t* screen,mtg::HomeFaceHost& h)override{++builds;host=&h;auto* l=lv_label_create(screen);lv_label_set_text(l,"STUB FACE");}
   void refresh(mtg::HomeFaceHost&)override{}
   bool rotate(mtg::HomeFaceHost&,std::int64_t d)override{if(!claim)return false;rotated+=d;return true;}
   void tick(mtg::HomeFaceHost&,std::uint32_t)override{++ticks;}
  } face;
  mtg::GameState faceGame;faceGame.startNewGame(4,mtg::GameFormat::Commander);
  mtg::AppUI faceUI(faceGame,hardware,device,random);app=&faceUI;faceUI.setHomeFace(&face);faceUI.goHome();tick(5);
  check(face.builds>0&&face.ticks>0&&find(lv_screen_active(),"STUB FACE")&&!find(lv_screen_active(),LV_SYMBOL_SETTINGS)&&!find(lv_screen_active(),"Undo"),"a home face replaces the main face, its gear button and Undo arc");
  rotate(-3);check(faceGame.player().life==37,"unclaimed knob turns change own life");
  face.claim=true;rotate(2);check(faceGame.player().life==37&&face.rotated==2,"a face can claim knob turns");face.claim=false;
  auto others=face.host->opponents();
  check(others.size()==3&&others[0].seat==2&&others[0].name=="P2"&&others[2].life==40&&others[1].editable,"host lists local opponents");
  check(face.host->adjustOpponentLife(3,-5)&&faceGame.life(3)==35,"host edits a local opponent's life");
  check(std::string(face.host->palette().name)==mtg::faceDesigns[0].name,"host exposes the selected colour scheme");
  tick(40);check(face.host->adjustOwnLife(1)&&faceGame.player().life==38,"host edits own life");
  face.host->openMenu();tick(5);
  check(find(lv_screen_active(),"Undo")&&find(lv_screen_active(),"Poison")&&find(lv_screen_active(),"ComDmg")&&find(lv_screen_active(),"Colors")&&find(lv_screen_active(),"End Game")&&!find(lv_screen_active(),"Watch Face")&&!find(lv_screen_active(),"New Game"),"home-face menu offers Undo, Poison and Commander");
  screenshot("ui-homeface-menu.bmp");
  click("Undo");tick(5);check(faceGame.player().life==37&&find(lv_screen_active(),"STUB FACE"),"menu Undo reverts the last edit and returns to the face");
  face.host->openMenu();tick(5);click("Poison");tick(5);check(find(lv_screen_active(),"POISON"),"menu opens the poison counter");
  click("Close");tick(5);check(find(lv_screen_active(),"STUB FACE"),"poison returns to the face");
  face.host->openMenu();tick(5);click("ComDmg");tick(5);check(!find(lv_screen_active(),"STUB FACE")&&find(lv_screen_active(),"Back"),"menu opens commander damage");
  click("Back");tick(5);check(find(lv_screen_active(),"STUB FACE"),"commander damage returns to the face");
  faceUI.setTitle("M L C","MAGIC LIFE COUNTER");faceUI.showStartup();tick(5);check(find(lv_screen_active(),"M L C")&&find(lv_screen_active(),"MAGIC LIFE COUNTER")&&!find(lv_screen_active(),"A R C A N A"),"launcher apps can brand the start screen");
  faceGame.startNewGame(2,mtg::GameFormat::Classic);faceUI.goHome();tick(5);face.host->openMenu();tick(5);
  check(!find(lv_screen_active(),"ComDmg")&&find(lv_screen_active(),"Poison"),"no commander entry without commander damage");
  click("Back");tick(5);check(find(lv_screen_active(),"STUB FACE"),"menu Back returns to the face");
  app=&ui;
 }
 lv_deinit();std::cout<<"All round-screen counter interaction checks passed\n";
}
