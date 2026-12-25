#include "ui_renderer.h"
#include "page_descriptors.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <filesystem>
#include <cstdlib>
using namespace groove;
static unsigned violations=0,controls=0,failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::printf("FAIL line=%d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(false)
static void grammar(const Performance& u){
 auto type=screen_type(u);
 for(unsigned i=0;i<8;++i){const auto top=u.soft_presentation(i);if(!*top.label)continue;++controls;
  if(top_placement_exception(u,i)){CHECK(u.layer_page() && (i==2 || i==3) && top.work==ui::TopWork::Execute);continue;}
  if(type!=ui::ScreenType::Selection && type!=ui::ScreenType::Transient){bool bad=i<4?top.work!=ui::TopWork::Selection:top.work==ui::TopWork::Selection;if(bad){++violations;std::printf("grammar mode=%s shift=%d top=%u label=%s role=%s\n",mode_name(u.mode()),u.shifted(),i+1,top.label,ui::top_work_name(top.work));}}
 }
}
static void live_tools(){
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 p->tracks[0].instrument=Instrument::PolySaw;p->routing.groups[2].members=1;
 auto e=std::make_unique<Engine>();CHECK(e->stage_project(*p));
 auto u=std::make_unique<Performance>(*e,*p);
 auto renderer=std::make_unique<UiRenderer>();
 std::string words;
 renderer->text_observer=[](const SoftwareCanvas::TextPlacement& item,void* data){
  auto& out=*static_cast<std::string*>(data);
  if(!std::strcmp(item.text,"ATTACHED SNAPSHOT") || !std::strcmp(item.text,"ENTER STOPS THE SEQUENCER AND RELEASES HELD NOTES"))
   CHECK(item.y>=ui::Layout::body_y && item.y+10<=ui::Layout::legend_y);
  if(!std::strcmp(item.text,"TOP BUTTONS"))out.clear(); // Discard the page drawn under HELP.
  out+=item.text;out+='\n';
 };
 renderer->text_observer_context=&words;
 auto draw=[&]{words.clear();renderer->invalidate();renderer->draw(*p,*u);};
 auto seen=[&](const char* label){return words.find(std::string(label)+"\n")!=std::string::npos;};
 auto tick=[&]{float audio[128]{};e->render(audio,64);u->poll();};
 auto tools=[&]{
  CHECK(u->control(6,1) && u->control(6,0));
  u->set_shift(true);CHECK(u->soft_key(7));u->set_shift(false);
  CHECK(u->on_perform_page(PerformTools));
 };
 tick();
 u->set_mode(UiMode::Perform);
 CHECK(u->soft_key(5) && u->vocoder_ready());
 CHECK(p->tracks[0].insert_fx[0]==19 && p->tracks[0].insert_fx[1]==1 &&
       p->tracks[0].insert_fx[2]==0 && p->tracks[0].insert_fx[3]==1);
 CHECK(u->pad(12,0x10,4095) && u->pad(12,0x20,0));
 CHECK(u->knob(2,-1000) && p->tracks[0].insert_fx[3]<1);
 grammar(*u);
 tools();CHECK(u->soft_key(5) && u->on_perform_page(PerformFxMap));grammar(*u);
 draw();
 for(const char* item:{"TRACK FX","GROUP C","MASTER FX","LIVE FX","PRESET FX","ON","OFF","PLAY"})CHECK(seen(item));
 CHECK(u->soft_key(0) && u->mode()==UiMode::Effects && u->fx_page()==5);
 tools();CHECK(u->soft_key(5) && u->soft_key(4) && u->mode()==UiMode::Routing && u->group_cursor()==2);
 tools();CHECK(u->soft_key(5) && u->soft_key(5) && u->mode()==UiMode::Effects && u->fx_page()==0);
 tools();CHECK(u->soft_key(5) && u->soft_key(6) && u->on_perform_page(PerformLiveFx));
 tools();CHECK(u->soft_key(5) && u->soft_key(7) && u->browser_editing());
 CHECK(!std::strcmp(u->knob_label(2),"INCLUDE FX"));u->cancel_browser_edit();
 CHECK(u->on_perform_page(PerformFxMap));
 CHECK(u->select_track(1) && !std::strcmp(u->soft_label(4),"ROUTING"));
 CHECK(u->soft_key(4) && u->mode()==UiMode::Routing && !u->routing_fx_page());
 CHECK(u->select_track(0));
 tools();CHECK(u->soft_key(4) && u->recording_page());grammar(*u);
 CHECK(!std::strcmp(u->knob_label(0),"RECORD BUS"));
 CHECK(u->control(8,0x10) && u->control(8,0) && u->mode()==UiMode::Browser);
 CHECK(u->take_file_action()==FileAction::OpenRecordings);
 CHECK(u->page_back() && u->recording_page());
 CHECK(u->soft_key(4) && u->take_file_action()==FileAction::Capture);
 CHECK(u->play());tick();
 tools();CHECK(u->soft_key(6) && u->playing() && !u->multitimbral());grammar(*u);
 draw();CHECK(seen("ENTER STOPS THE SEQUENCER AND RELEASES HELD NOTES"));
 CHECK(u->soft_key(4));tick();CHECK(u->multitimbral() && !u->playing());
 CHECK(u->soft_key(4));tick();CHECK(!u->multitimbral() && !u->playing());
 u->set_mode(UiMode::Mixer);
 CHECK(!std::strcmp(u->soft_label(0),"SIGNAL") && !std::strcmp(u->soft_label(1),"PEAKS"));
 CHECK(u->soft_key(1));
 CHECK(!std::strcmp(u->soft_label(4),"LOUDEST") && !std::strcmp(u->soft_label(5),"CLEAR PK"));
 CHECK(u->soft_key(0));
 CHECK(!std::strcmp(u->soft_label(4),"FREEZE") && !std::strcmp(u->soft_label(5),"TWIN"));
 CHECK(!std::strcmp(u->soft_label(6),"PAT NEXT"));
 CHECK(u->soft_key(6) && p->active_pattern==1);
 u->set_mode(UiMode::Keyboard);
 CHECK(u->pad(12,0x10,4095));tick();
 TransferView transfer;transfer.active=true;transfer.started=true;u->transfer_view(transfer);
 CHECK(!u->pad(12,0x10,4095));draw();
 CHECK(seen("PERFORMANCE PAUSED / CLOSE TO RESUME"));
 u->transfer_view({});
 CHECK(u->pad(12,0x10,4095) && u->pad(12,0x20,0));tick();
 // Exercise actual byte transitions, including a held SHIFT. Direct calls to
 // encoder_push() bypass the controller's direction dispatch.
 auto edge=[&](uint8_t mask){
  const uint8_t shift=u->shifted()?0x40:0;
  CHECK(u->control(1,shift|mask) && u->control(1,shift));
 };
 auto inspect_help=[&]{
  const auto original=u->navigation();
  u->set_shift(true);CHECK(u->control(7,4));u->set_shift(false);
  CHECK(u->help_visible());draw();CHECK(seen("PAGE HELP"));
  edge(0x20);
  for(bool shift:{false,true}){
   u->set_shift(shift);draw();CHECK(seen("TOP BUTTONS") && seen("KNOBS"));
   for(unsigned key=0;key<8;++key){
    if(*u->soft_label(key))CHECK(seen(u->soft_label(key)));
    if(*u->knob_label(key))CHECK(seen(u->knob_label(key)));
   }
  }
  u->set_shift(false);
  CHECK(u->soft_key(4));edge(1);CHECK(u->knob(0,100));
  CHECK(u->page_map() && u->page_cursor()==unsigned(u->mode()));
  draw();CHECK(seen("PAGE MAP    01 - 10"));
  const unsigned start=u->page_cursor();
  const unsigned row=start%5,col=start/5;
  ui::LedFrame map_leds;u->led_frame(map_leds);
  CHECK(bool(map_leds.buttons[58])==(row>0) && bool(map_leds.buttons[61])==(row<4));
  CHECK(bool(map_leds.buttons[59])==(col>0) && bool(map_leds.buttons[60])==(col<3));
  edge(0x04);CHECK(u->page_cursor()==start-(row>0));
  if(row)edge(0x10);
  edge(0x10);CHECK(u->page_cursor()==start+(row<4));
  if(row<4)edge(0x04);
  edge(0x20);CHECK(u->page_cursor()==start-(col?5:0));
  if(col)edge(0x08);
  edge(0x08);CHECK(u->page_cursor()==start+(col<3?5:0));
  CHECK(u->control(7,0) && !u->help_visible() && u->navigation()==original);
 };
 for(unsigned i=0;i<kPageDescriptorCount;++i){
  u->set_mode(UiMode(i));draw();CHECK(seen(page_family_name(UiMode(i))));inspect_help();
  if(u->mode()==UiMode::Scene){
   u->set_shift(true);CHECK(u->soft_key(5) && u->scene_panel());grammar(*u);
   u->set_shift(false);grammar(*u);
   CHECK(u->soft_key(0) && !u->scene_panel());
  }
  u->set_shift(true);CHECK(u->control(7,4));edge(1);CHECK(u->page_map());
  int delta=i+1<kPageDescriptorCount?1:-1;
  CHECK(u->encoder(delta));edge(1);CHECK(!u->page_map());u->set_shift(false);
  CHECK(u->control(7,0) && u->mode()==UiMode(int(i)+delta));
 }
 for(unsigned face=0;face<PerformPageCount;++face){
  CHECK(u->control(6,1) && u->control(6,0));
  if(face==PerformTimeline){CHECK(u->soft_key(7) && u->soft_key(1));}
  else if(face==PerformVocoder){CHECK(u->soft_key(5));}
  else if(face>=PerformTools){
   tools();
   if(face!=PerformTools)CHECK(u->soft_key(face==PerformVowel?3:face==PerformRecording?4:face==PerformFxMap?5:6));
  }else if(face!=PerformMorph)CHECK(u->soft_key(face==PerformLiveFx?6:face==PerformLooper?7:face));
  CHECK(u->performance_page()==face);inspect_help();
 }
}
static void live_mix(){
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 p->tracks[0].instrument=Instrument::PolySaw;
 p->audio[15].kind=TrackKind::Audio;
 auto e=std::make_unique<Engine>();CHECK(e->stage_project(*p));
 auto u=std::make_unique<Performance>(*e,*p);
 auto pump=[&](){
  float audio[48];
  for(unsigned i=0;i<16;++i)e->render(audio,24);
  u->poll();
 };
 pump();CHECK(u->play());pump();
 u->set_mode(UiMode::Perform);u->set_shift(true);CHECK(u->soft_key(7));
 CHECK(u->on_perform_page(PerformTools));
 CHECK(!perform_button_control(5,u->perform_controls()).enabled);
 CHECK(u->soft_key(4));CHECK(perform_button_control(5,u->perform_controls()).enabled);
 const float level=p->tracks[0].level;
 CHECK(u->set_parameter(1,.2f));CHECK(u->set_parameter(2,-.4f));
 CHECK(u->set_parameter(5,.3f));CHECK(u->set_parameter(10,.6f));
 CHECK(u->macro_value(7,.85f,true));
 CHECK(u->mute_or_solo(15,false));CHECK(u->mute_or_solo(0,true));
 p->audio[15].gain=.125f;
 track_at(*p,0,0).steps[3].enabled=true;
 pump();
 const auto before=e->samples_rendered();
 CHECK(u->soft_key(5));pump();
 CHECK(e->diagnostic_playing() && e->samples_rendered()==before+384);
 CHECK(p->tracks[0].level==level && p->tracks[0].pan==0 && p->tracks[0].delay_send==0 && p->tracks[0].reverb_send==0);
 CHECK(!p->muted_tracks && !p->solo_tracks && !p->macros[7].active);
 CHECK(p->audio[15].gain==.8f && track_at(*p,0,0).steps[3].enabled);
 CHECK(!std::strcmp(u->undo_target(),"MIX"));
 CHECK(u->undo());pump();
 CHECK(p->tracks[0].level==.2f && p->tracks[0].pan==-.4f && p->tracks[0].delay_send==.3f && p->tracks[0].reverb_send==.6f);
 CHECK(p->muted_tracks==0x8000 && p->solo_tracks==1 && p->macros[7].active && p->macros[7].value==.85f);
 CHECK(p->audio[15].gain==.125f);
 CHECK(u->redo());pump();CHECK(p->tracks[0].level==level);
 CHECK(u->set_parameter(1,.15f));
 while(e->command_space())CHECK(e->submit({CommandType::SetTempo,0,0,120}));
 CHECK(!u->soft_key(5));CHECK(p->tracks[0].level==.15f);
 pump();CHECK(u->soft_key(5));pump();CHECK(p->tracks[0].level==level);
 CHECK(e->diagnostic_playing());
 // The payload queue can fill before the general command queue. A rejected
 // recall must leave the previous edit at the top of the history.
 for(unsigned i=0;i<4;++i)CHECK(u->soft_key(5));
 CHECK(u->set_parameter(1,.3f));
 CHECK(!u->soft_key(5) && p->tracks[0].level==.3f);
 CHECK(!std::strcmp(u->undo_target(),"PARAMETER"));
 pump();
 constexpr unsigned row=morph_index(1);
 p->morph_a[0].values[row]=.21f;
 CHECK(u->soft_key(5));pump();
 CHECK(u->morph_select_set(3));pump();
 const float other=p->morph_a[0].values[row];
 CHECK(!u->soft_key(5));
 CHECK(u->undo());pump();
 CHECK(p->morph_set==3 && p->morph_a[0].values[row]==other);
 CHECK(p->morph_extra_a[0][0].values[row]==.21f);
 CHECK(u->morph_select_set(0));pump();
 CHECK(p->morph_a[0].values[row]==.21f);
 CHECK(u->redo());pump();
 CHECK(p->tracks[0].level==level);
 u->project_loaded();CHECK(!u->perform_controls().mix_stored);
}
static void held_mix(){
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 p->tracks[0].instrument=Instrument::PolySaw;
 auto e=std::make_unique<Engine>();CHECK(e->stage_project(*p));
 auto u=std::make_unique<Performance>(*e,*p);
 auto peak=[&](){
  float audio[48];float maximum=0;
  for(unsigned i=0;i<200;++i){
   e->render(audio,24);
   if(i>=180)for(float x:audio)if(__builtin_fabsf(x)>maximum)maximum=__builtin_fabsf(x);
  }
  u->poll();return maximum;
 };
 peak();CHECK(u->play());peak();
 u->set_mode(UiMode::Perform);u->set_shift(true);CHECK(u->soft_key(7));CHECK(u->soft_key(4));
 Command key{CommandType::Trigger,0,0,105};key.scalar=60;key.parameter=2;
 CHECK(e->submit(key));CHECK(peak()>.001f);
 CHECK(u->set_parameter(1,0));CHECK(peak()<.0001f);
 CHECK(u->soft_key(5));CHECK(peak()>.001f);
 CHECK(u->undo());CHECK(peak()<.0001f);
 CHECK(u->redo());CHECK(peak()>.001f);
 CHECK(e->diagnostic_playing() && !e->event_dropped());
}
int main(){
 held_mix();live_mix();
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);p->tracks[0].instrument=Instrument::PlaitsMacro;p->ui.motion=0;
 auto e=std::make_unique<Engine>();CHECK(e->stage_project(*p));Performance u(*e,*p);uint64_t samples=0;
 auto advance=[&](unsigned frames=4800){float audio[128]{};while(frames){unsigned n=frames>64?64:frames;e->render(audio,n);samples+=n;u.animate(5000+samples/48);u.poll();frames-=n;}};
 advance();u.set_mode(UiMode::Synth);CHECK(u.soft_key(0));auto id=engine_target(Instrument::PlaitsMacro,0);unsigned edit_knob=0;while(edit_knob<8 && u.knob_parameter(edit_knob)!=id)++edit_knob;CHECK(edit_knob<8);CHECK(engine_target(id));CHECK(std::strcmp(u.knob_label(0),"TEMPO"));
 float base=parameter_base(*p,track_at(*p,0,0),id);MacroRoute route{};route.enabled=true;route.tracks=1;route.parameter=id;route.low=.15f;route.high=.85f;route.mode=LayerMode::Replace;
 CHECK(u.macro_route(0,0,route) && u.macro_value(0,1,true));advance();CHECK(u.knob_display_value(edit_knob)>.8f && (u.knob_origin(edit_knob).sources&FromMacro));CHECK(parameter_base(*p,track_at(*p,0,0),id)==base);
 CHECK(u.set_parameter(id,.5f));CHECK(u.set_lock(0,id,.2f));u.set_mode(UiMode::Step);CHECK(u.pad(12,0x10,4000));CHECK(u.pad(12,0x20,0));u.set_mode(UiMode::Synth);CHECK(u.play());advance(1000);advance(2400);CHECK(fabsf(u.knob_display_value(edit_knob)-.2f)<.02f);CHECK((u.knob_origin(edit_knob).sources&FromLock) && u.knob_origin(edit_knob).step==0);
 {
  auto renderer=std::make_unique<UiRenderer>();std::string words;
  renderer->text_observer=[](const SoftwareCanvas::TextPlacement& item,void* context){
   if(item.y>=ui::Layout::overlay_y){auto& output=*static_cast<std::string*>(context);output+=item.text;output+='\n';}
  };
  renderer->text_observer_context=&words;
  CHECK(u.control(10,0x80>>edit_knob));renderer->draw(*p,u);
  CHECK(words.find("SET ")!=std::string::npos && words.find("LOCK 1 ")!=std::string::npos);
  CHECK(u.control(10,0));
 }
 u.stop();advance(64);
 u.set_mode(UiMode::Perform);CHECK(u.soft_key(3) && u.performance_page()==3);CHECK(u.soft_key(2) && u.performance_page()==2);CHECK(u.soft_key(0) && u.performance_page()==0);CHECK(u.soft_key(1) && u.performance_page()==1);
 for(unsigned shift=0;shift<2;++shift){u.set_shift(shift);CHECK(!std::strcmp(u.soft_label(7),shift?"LIVE TOOLS":"LOOPER"));}u.set_shift(false);CHECK(u.soft_key(7) && u.audio_page());u.soft_key(7);CHECK(!u.audio_page());
 u.set_mode(UiMode::Settings);for(unsigned page=0;page<7;++page){while(u.settings_page()<page)CHECK(u.encoder_direction(0x08));CHECK(*u.knob_label(0));for(unsigned k=1;k<8;++k){CHECK(!*u.knob_label(k));CHECK(!u.knob(k,1000));}if(u.settings_count()>1){const char* name=u.knob_label(0);CHECK(u.encoder(1));CHECK(std::strcmp(name,u.knob_label(0)));CHECK(u.encoder(-1));}}
 CHECK(!std::strcmp(u.knob_label(0),"SPACE UNIT"));CHECK(u.knob(0,1000) && u.system_space_unit()==1);
 u.set_mode(UiMode::Browser);u.take_file_action();CHECK(!std::strcmp(u.knob_label(6),"AUDITION LEVEL"));CHECK(!std::strcmp(u.knob_label(7),"FAV FILTER"));CHECK(u.knob(7,1000));CHECK(u.browser().favorites_only && u.take_file_action()==FileAction::Refresh);CHECK(!std::strcmp(u.soft_label(6),"PROJECT"));
 u.set_mode(UiMode::Sampler);CHECK(u.soft_key(5) && u.erase_confirmation());CHECK(!std::strcmp(u.soft_label(0),"CONFIRM") && !std::strcmp(u.soft_label(1),"CANCEL"));CHECK(u.take_file_action()==FileAction::None);
 for(unsigned k=0;k<8;++k){CHECK(!*u.knob_label(k));CHECK(!u.knob(k,1000));}
 CHECK(!u.knob_overlay_mask());
 CHECK(u.soft_key(1));CHECK(!u.modal_active() && u.take_file_action()==FileAction::None);CHECK(u.soft_key(5) && u.soft_key(0));CHECK(u.take_file_action()==FileAction::MapPads);
 u.set_mode(UiMode::Diagnostics);for(unsigned i=0;i<4;++i)CHECK(!*u.soft_label(i));CHECK(!u.encoder_direction_available(0x08));
 auto lane=p->audio[0];lane.kind=TrackKind::Looper;CHECK(u.set_audio_lane(0,lane));u.set_mode(UiMode::Synth);CHECK(u.mode()==UiMode::Synth);lane.kind=TrackKind::Instrument;CHECK(u.set_audio_lane(0,lane));
 u.set_mode(UiMode::Synth);CHECK(u.soft_key(1));for(unsigned i=0;i<8;++i){CHECK(u.knob_parameter(i)==channel_parameter(i));CHECK(!std::strcmp(u.knob_label(i),channel_name(i)));}
 CHECK(u.set_parameter(1,.3f));float prior_cutoff=track_at(*p,0,0).cutoff;CHECK(u.knob(0,1000));CHECK(track_at(*p,0,0).level>.3f && track_at(*p,0,0).cutoff==prior_cutoff);
 for(unsigned page:{0u,2u}){u.set_mode(UiMode::Perform);CHECK(u.soft_key(page));for(unsigned i=0;i<8;++i){CHECK(u.knob_parameter(i)==channel_parameter(i));CHECK(!std::strcmp(u.knob_label(i),channel_name(i)));}}
 // Physical transfer entry keeps the established Top roles and blocks playing.
 u.set_mode(UiMode::Settings);while(u.settings_page()<6)CHECK(u.encoder_direction(0x08));CHECK(!std::strcmp(u.soft_label(4),"FILE TRANSFER"));CHECK(u.soft_key(4) && u.take_transfer_request());
 TransferView transfer;transfer.active=true;transfer.remaining=600;
 transfer.wifi_available=false;u.transfer_view(transfer);
 CHECK(!u.soft_enabled(1) && !u.soft_key(1) && u.soft_selected(2));
 transfer.wifi_available=true;u.transfer_view(transfer);CHECK(u.soft_selected(2) && !u.soft_selected(1) && !u.soft_enabled(0) && !u.soft_key(0));CHECK(u.soft_key(1) && u.transfer_view().station() && u.soft_selected(1));CHECK(u.soft_key(4) && u.take_transfer_start());
 for(unsigned i=0;i<8;++i){CHECK(!*u.knob_label(i));}
 CHECK(!u.dispatch({ControllerInput::Type::Knob,0,1000}));CHECK(!u.dispatch({ControllerInput::Type::Pad,0,4000}));CHECK(!u.knob(0,1000) && !u.pad(0,0x10,4000) && !u.encoder(1) && !u.strip_input(100,1024));ui::LedFrame transfer_leds;u.led_frame(transfer_leds);CHECK(transfer_leds.buttons[17] && transfer_leds.buttons[19] && transfer_leds.buttons[13] && !transfer_leds.buttons[12] && !transfer_leds.buttons[14]);for(auto pad:transfer_leds.pads){CHECK(!pad);}CHECK(u.soft_key(5) && u.take_transfer_browse() && u.take_transfer_close());transfer.started=true;u.transfer_view(transfer);CHECK(!u.soft_enabled(0) && !u.soft_enabled(4) && u.soft_enabled(7));CHECK(u.control(1,0x80) && u.take_transfer_close());u.control(1,0);
 if(const char* output=std::getenv("MGX_TRANSFER_FRAMES")){std::filesystem::create_directories(output);auto renderer=std::make_unique<UiRenderer>();for(unsigned theme=0;theme<ui::Theme::kCount;++theme){p->ui.theme=uint8_t(theme);auto themed=std::make_unique<Performance>(*e,*p);auto preferences=themed->device_settings();preferences.theme=uint8_t(theme);CHECK(themed->set_device_settings(preferences));for(unsigned state=0;state<4;++state){transfer.usb=state==3;transfer.wired=state!=1;transfer.active=true;transfer.started=state>0;transfer.failed=false;transfer.remaining=state==3?30:state?543:600;transfer.received=state==1?5*1024*1024:0;transfer.length=state==1?12*1024*1024:0;copy_text(transfer.ssid,sizeof transfer.ssid,state==3?"USB-C / MGF1 v1":transfer.wired?"ETHERNET / DHCP":"EXISTING WI-FI");copy_text(transfer.code,sizeof transfer.code,"7b2e59c1");copy_text(transfer.address,sizeof transfer.address,"http://192.0.2.42/");copy_text(transfer.discovery,sizeof transfer.discovery,state==3?"":"yadokari.local");copy_text(transfer.status,sizeof transfer.status,state==3?"USB FILE SESSION":state==2?"HASH_MISMATCH":state?"RECEIVING":"READY TO START");themed->transfer_view(transfer);renderer->draw(*p,*themed);char path[512];std::snprintf(path,sizeof path,"%s/theme-%u-transfer-%u.ppm",output,theme,state);FILE* image=std::fopen(path,"wb");CHECK(image);if(!image)continue;if(image){std::fprintf(image,"P6\n960 272\n255\n");for(unsigned y=0;y<272;++y)for(unsigned x=0;x<960;++x){uint32_t pixel=renderer->pixels[x/480][y*480+x%480];unsigned char rgb[]={uint8_t(pixel>>16),uint8_t(pixel>>8),uint8_t(pixel)};CHECK(std::fwrite(rgb,1,3,image)==3);}std::fclose(image);}}}p->ui.theme=0;u.sync_ui_settings();}
 u.transfer_view({});
 // Provider semantics are inspected for every mode, engine and reachable local face.
 for(unsigned mode=0;mode<kPageDescriptorCount;++mode){u.set_shift(false);u.set_mode(UiMode(mode));for(unsigned page=0;page<7;++page){for(unsigned shift=0;shift<2;++shift){u.set_shift(shift);grammar(u);}u.set_shift(false);u.encoder_direction(0x08);}}
 CHECK(u.select_track(0));
 for(unsigned engine=0;engine<instrument_count();++engine){p->tracks[0].instrument=Instrument(engine);u.set_mode(UiMode::Synth);for(unsigned page=0;page<4;++page){u.set_shift(false);u.set_mode(UiMode::Synth);u.page_top_key(page);for(unsigned shift=0;shift<2;++shift){u.set_shift(shift);grammar(u);}u.set_shift(false);if(u.modal_active())u.modal_cancel();}}
 CHECK(!violations);CHECK(controls>500);CHECK(ui::Layout::legend_y==ui::Layout::overlay_y && ui::Layout::tracker_rows==9);
 for(unsigned i=0;i<ui::Theme::kCount;++i){const auto& theme=ui::Theme::by_index(i);CHECK(theme.value_edit==theme.accent);}

 live_tools();
 std::printf("Wave11 grammar: %u Top controls, all modes/engines, K1 settings, live macro/lock values, single diagnostics, audio entry, cancellation and palette inspected\n",controls);
 std::printf("Collected failures=%u, placement violations=%u\n",failures,violations);
 return failures || violations?1:0;
}
