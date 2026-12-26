#include "page_descriptors.h"
#include "ui_renderer.h"
#include "ui/phrase_view.h"
#include "ui/response_models.h"
#include "ui/route_display.h"
#include "ui/text_alignment.h"
#include "future_factory_presets.h"
#include <cassert>
#include <cstring>
#include <memory>
#include <cstdio>
using namespace groove;
static uint64_t roi(const ui::Widgets& w,unsigned side){uint64_t h=1469598103934665603ull;for(int y=80;y<ui::Layout::content_end;++y)for(int x=20;x<460;++x)h=(h^w.pixels[side][y*480+x])*1099511628211ull;return h;}
static void response_views(){
 const auto cutoff=engine_target(Instrument::VirtualAnalog,4);
 const auto hz=ui::route_display(cutoff,LayerMode::Replace,2200);
 assert(hz.value==2200 && !strcmp(hz.unit,"Hz") && hz.precision==0);
 const auto cents=ui::route_display(engine_target(Instrument::VirtualAnalog,2),LayerMode::Replace,-7);
 assert(cents.value==-7 && !strcmp(cents.unit,"ct") && cents.precision==1);
 assert(ui::route_display(engine_target(Instrument::WestCoast,0),LayerMode::Replace,.5f).value==4.5f);
 assert(ui::route_display(3,LayerMode::Replace,.25f).value==25);
 assert(ui::route_display(72,LayerMode::Replace,10).value==10);
 assert(ui::route_display(3,LayerMode::Multiply,.25f).value==.25f);
 const auto dry=ui::CombTail::estimate(.5f,0,48000);
 const auto damped=ui::CombTail::estimate(.5f,.7f,48000);
 assert(fabsf(dry.low_seconds-dry.high_seconds)<.00001f);
 assert(damped.low_seconds==dry.low_seconds && damped.high_seconds<dry.high_seconds);
 assert(ui::CombTail::estimate(1,.7f,48000).low_seconds>damped.low_seconds);
 assert(ui::compressor_out_db(-30,-18,4)==-30);
 assert(ui::compressor_out_db(-2,-18,4)==-14);
 assert(fabsf(ui::reduction_db(.5f)-6.0206f)<.001f);
 auto p=std::make_unique<ProjectState>();
 p->ui.motion=0;p->tracks[0].instrument=Instrument::DaisySynth;
 auto e=std::make_unique<Engine>();
 auto u=std::make_unique<Performance>(*e,*p);
 auto view=std::make_unique<UiRenderer>();
 assert(e->stage_project(*p));u->project_loaded();u->animate(2000);
 auto draw=[&](int side){view->draw(*p,*u);return roi(*view,side);};
 u->set_mode(UiMode::Effects);
 assert(u->soft_key(0));auto echoes=draw(0);auto tail=draw(1);
 p->tempo=96;assert(draw(0)!=echoes && draw(1)==tail);
 p->effects.reverb_damp=.87f;assert(draw(1)!=tail);
 u->set_mode(UiMode::Modulation);
 assert(u->soft_key(0));const auto flat=draw(1);
 track_at(*p,0,0).lfo_depth=.75f;assert(draw(1)!=flat);
 assert(u->soft_key(2));auto line=draw(1);
 p->macros[0].routes[0].curve=MacroCurve::Smooth;assert(draw(1)!=line);
 u->set_mode(UiMode::Synth);assert(u->soft_key(2));
 auto env=draw(1);track_at(*p,0,0).daisy_adsr[3]=.9f;assert(draw(1)!=env);
}
static void phrase_views(){
 auto p=std::make_unique<ProjectState>();
 p->ui.motion=0;
 p->tracks[0].instrument=Instrument::VirtualAnalog;
 auto t=track_at(*p,0,0);
 t.root_note=60;
 t.scale_mask=0xfff;
 t.length=16;
 auto& s=t.steps[0];s.enabled=true;s.note=60;s.chord[0]=64;s.chord[1]=67;
 uint8_t notes[kStepNotes]{};
 assert(ui::step_pitches(t,s,notes)==3 && notes[0]==60 && notes[1]==64 && notes[2]==67);
 t.transpose=-12;
 assert(ui::step_pitches(t,s,notes)==3 && notes[0]==48 && notes[2]==55);
 t.transpose=0;
 s.enabled=false;assert(!ui::step_pitches(t,s,notes));s.enabled=true;
 s.ratchet=2;s.microtiming=-24;s.gate=48;
 auto first=ui::RollSpan::hit(s,1,0,384,16),second=ui::RollSpan::hit(s,1,1,384,16);
 assert(first.start==18 && first.end==24 && second.start==30 && second.end==36);
 for(unsigned note=0;note<128;++note){
  ui::KeyMap k;k.select(note);k.fit();
  assert(k.low>=0 && k.high<128 && k.low<=int(note) && k.high>=int(note));
  assert(!ui::black_key(k.low) && !ui::black_key(k.high));
 }
 auto e=std::make_unique<Engine>();
 auto u=std::make_unique<Performance>(*e,*p);
 auto view=std::make_unique<UiRenderer>();
 assert(e->stage_project(*p));u->project_loaded();u->animate(2000);
 auto draw=[&](){
  view->draw(*p,*u);
  for(int y=ui::Layout::content_end;y<ui::Layout::legend_y;++y)
   for(int x=0;x<480;++x)assert(view->pixels[1][y*480+x]==view->theme.background);
  return roi(*view,1);
 };
 u->set_mode(UiMode::Pad);
 const auto rhythm=draw();
 auto other=track_at(*p,0,1);
 other.steps[5].enabled=true;other.steps[5].velocity=120;
 assert(draw()!=rhythm);other.length=5;assert(draw()!=rhythm);
 u->set_mode(UiMode::Step);
 auto roll=draw();
 s.chord[1]=72;assert(draw()!=roll);roll=draw();
 s.gate=120;assert(draw()!=roll);roll=draw();
 s.microtiming=15;assert(draw()!=roll);roll=draw();
 s.ratchet=1;assert(draw()!=roll);
 u->set_mode(UiMode::Keyboard);
 auto idle=draw();
 assert(u->pad(12,0x10,3500));auto one=draw();assert(one!=idle);
 assert(u->pad(13,0x10,3500));assert(draw()!=one);
 u->pad(13,0x20,0);assert(draw()==one);
 u->pad(12,0x20,0);assert(draw()==idle);
 u->set_mode(UiMode::Chord);
 const auto preview=draw();
 assert(u->pad(12,0x10,3500));assert(draw()!=preview);
 const auto before=u->key_pitches(0);assert(before.count);
 p->ui.chord_inversion=1;p->ui.keyboard_octave[0]=1;
 auto sustained=u->key_pitches(0);
 assert(!memcmp(&sustained,&before,sizeof before));
 u->pad(12,0x20,0);
 auto next=u->key_pitches(0);assert(memcmp(&before,&next,sizeof before));
 p->ui.chord_inversion=0;p->ui.keyboard_octave[0]=0;
 assert(draw()==preview);
 assert(u->control(5,8) && u->control(4,2) && u->control(4,0) && u->control(5,0));
 assert(u->keyboard_pinned());u->set_mode(UiMode::Chord);
 assert(u->pad(12,0x10,3500));assert(u->key_pitches(0).count==1);
 u->pad(12,0x20,0);
}
int main(){
 phrase_views();response_views();
 for(unsigned i=0;i<instrument_count();++i){
  const auto* d=engine_descriptor(i);assert(d && d->visual.caption && unsigned(d->visual.element)<=unsigned(VisualElement::Response));
  auto hero=d->page.hero;
  if(hero==HeroVisual::VocalTract){
   // Renderer geometry is covered by chimera_engine_test.
   assert(i==unsigned(Instrument::Chimera) && d->visual.element==VisualElement::None && d->visual.cadence==VisualCadence::Audio);
  }else if(hero!=HeroVisual::None && hero!=HeroVisual::MidiInfo){
   assert(d->visual.element!=VisualElement::None);
  }
 }
 for(unsigned i=0;i<kFxCount;++i){const auto* d=fx_descriptor(i);assert(d && d->visual.caption && d->visual.element!=VisualElement::None);}assert(!fx_descriptor(kFxCount));
 ui::VisualMotion motion;VisualData d;d.available=d.live=true;d.count=2;d.values[1]=1;d.phase=d.position=.1f;
 motion.update(1,1,0,d,true);d.phase=d.position=.9f;motion.update(1,2,10,d,true);auto middle=motion.update(1,2,35,d,true);assert(fabsf(middle.phase-.5f)<.001f);motion.update(1,2,60,d,true);assert(!motion.active(60));motion.update(1,3,70,d,true);assert(!motion.active(70));
 motion.update(2,1,80,d,true,true);d.phase=.1f;motion.update(2,2,90,d,true,true);middle=motion.update(2,2,115,d,true,true);assert(middle.phase<.001f || middle.phase>.999f);
 auto widgets=std::make_unique<ui::Widgets>();for(unsigned theme=0;theme<ui::Theme::kCount;++theme){widgets->theme=ui::Theme::by_index(theme);for(unsigned kind=1;kind<=6;++kind){VisualDeclaration decl;decl.element=VisualElement(kind);VisualData value;value.available=true;value.count=128;value.recorded=.6f;value.layers=2;value.point=true;value.phase=value.position=.25f;value.label="REAL DATA";for(unsigned i=0;i<128;++i){value.values[i]=.4f*sinf(float(i)*.12f);value.low[i]=-value.values[i];}widgets->fill(0,0,0,480,272,widgets->theme.background);widgets->visual_element(0,24,82,430,118,decl,value,widgets->theme.accent);auto first=roi(*widgets,0);widgets->fill(0,0,0,480,272,widgets->theme.background);widgets->visual_element(0,24,82,430,118,decl,value,widgets->theme.accent);assert(first==roi(*widgets,0));}}

 // A full-scale endpoint and a dense 128-bin profile must stay in their field.
 for(unsigned kind=0;kind<5;++kind){
  constexpr int x=17,y=21,w=48,h=30;
  auto& canvas=*widgets;
  canvas.fill(0,0,0,480,272,canvas.theme.background);
  const auto untouched=canvas.pixels[0][0];
  VisualData signal;signal.count=128;signal.point=true;signal.position=signal.phase=1;
  for(unsigned n=0;n<128;++n){signal.values[n]=n%2?1:0;signal.low[n]=-1;}
  if(kind==0)canvas.visual_scope(0,x,y,w,h,signal,canvas.theme.text);
  if(kind==1)canvas.visual_curve(0,x,y,w,h,signal,canvas.theme.text);
  if(kind==2)canvas.visual_bars(0,x,y,w,h,signal,canvas.theme.text);
  if(kind==3)canvas.visual_spectrum(0,x,y,w,h,signal,canvas.theme.text);
  if(kind==4)canvas.visual_ring(0,x,y,w,h,signal,canvas.theme.text,true);
  unsigned ink=0;
  for(int row=y-2;row<=y+h+2;++row)for(int col=x-2;col<=x+w+2;++col){
   if(canvas.pixels[0][row*480+col]==untouched)continue;
   assert(row>=y && row<y+h && col>=x && col<x+w);
   ++ink;
  }
  assert(ink>=w);
 }
 for(unsigned pad=0;pad<16;++pad){
  assert(live_fx_pad_effect(pad,false)==(pad>=2 && pad<=12?pad-1:0));
  assert(live_fx_pad_effect(pad,true)==(pad==2?12u:pad==3?13u:0u));
 }
 // Geometry contracts are measured on the final native pixel placements.
 unsigned observed=0;widgets->layout_band(76,131,64,194);widgets->text_observer=[](const SoftwareCanvas::TextPlacement& p,void* ctx){assert(!ui::alignment_errors(p));++*static_cast<unsigned*>(ctx);};widgets->text_observer_context=&observed;
 widgets->value_row(0,24,104,206,23,{"FOCUS","1.0 harm",0});widgets->value_row(0,248,104,206,23,{"WIDTH","16.0 harm",1});widgets->list_row(0,24,130,430,28,{"Sample name","PCM / 48K","READY"});widgets->centered_label(0,24,170,430,18,"CELL",widgets->theme.text);widgets->section(0,24,82,430,"HEADING");assert(observed>=8);widgets->text_observer=nullptr;widgets->layout_reset();
 auto models=std::make_unique<ProjectState>();make_empty_project(*models);auto mt=track_at(*models,0,0);mt.instrument=Instrument::PlaitsMacro;auto recipe=ui::control_recipe(mt,false);assert(recipe.presentation==VisualElement::Bars && recipe.count>=3 && !recipe.live);for(unsigned i=0;i<recipe.count;++i)assert(recipe.names[i] && recipe.values[i]>=0 && recipe.values[i]<=1);
 auto p=std::make_unique<ProjectState>();assert(make_future_factory_preset(*p,11));p->ui.motion=0;auto e=std::make_unique<Engine>();auto u=std::make_unique<Performance>(*e,*p);auto view=std::make_unique<UiRenderer>();assert(e->stage_project(*p));u->project_loaded();u->set_mode(UiMode::Synth);
 uint64_t samples=0;float block[256]{};auto advance=[&](unsigned frames){while(frames){unsigned n=frames>128?128:frames;e->render(block,n);samples+=n;u->animate(samples/48);u->poll();frames-=n;}};
 bool focus_seen=false,width_seen=false;struct Formatting {bool* focus;bool* width;} formatting{&focus_seen,&width_seen};view->text_observer=[](const SoftwareCanvas::TextPlacement& value,void* context){auto* flags=static_cast<Formatting*>(context);if(!std::strcmp(value.text,"1.0 harm"))*flags->focus=true;if(!std::strcmp(value.text,"16.0 harm"))*flags->width=true;assert(!std::strstr(value.text,"1600.0 harm"));};view->text_observer_context=&formatting;
 advance(7200);view->draw(*p,*u);assert(focus_seen && width_seen);auto idle=roi(*view,1);auto selected_pcm=ui::pcm_visual(*u,VisualSource::CapturePcm);assert(!std::strcmp(selected_pcm.label,"TRACK POST FADER / LIVE PCM"));auto relative=ui::engine_visual_data(engine_descriptor(unsigned(Instrument::Additive))->visual,track_at(*p,0,0),*u);float max_recipe=0;for(unsigned i=0;i<16;++i)max_recipe=fmaxf(max_recipe,relative.values[i]);assert(fabsf(max_recipe-1)<.0001f);advance(7200);view->draw(*p,*u);assert(idle==roi(*view,1));
 Command note{CommandType::MidiInput,0,60,0x90};note.scalar=100;assert(e->submit(note));advance(7200);auto data=ui::engine_visual_data(engine_descriptor(unsigned(Instrument::Additive))->visual,track_at(*p,0,0),*u);assert(data.live && data.count==16);view->draw(*p,*u);assert(idle!=roi(*view,1));
 // A view change must repaint during the same held note and never retarget a knob.
 const auto edit_target=u->knob_parameter(0);
 assert(u->encoder_push());view->draw(*p,*u);const auto trace=roi(*view,1);
 assert(trace!=idle && u->knob_parameter(0)==edit_target);
 assert(u->encoder_push());view->draw(*p,*u);assert(roi(*view,1)!=trace && u->knob_parameter(0)==edit_target);
 assert(u->encoder_push() && u->synth_monitor()==Performance::SynthMonitor::Engine);
 assert(e->submit({CommandType::Stop,0,0,0}));advance(9600);view->draw(*p,*u);auto silent=roi(*view,1);advance(7200);view->draw(*p,*u);assert(silent==roi(*view,1));
 assert(u->analysis());u->select_track(1);assert(!u->analysis());u->select_track(0);u->animate(samples/48+1000);assert(!u->analysis() && !u->visual_fresh());
 auto capture=ui::pcm_visual(*u,VisualSource::CapturePcm);assert(std::strcmp(capture.label,"GROUP CAPTURE / LIVE PCM"));
 mt.instrument=Instrument::Wavetable;mt.wavetable.values[0]=27;auto table=ui::engine_visual_data(engine_descriptor(unsigned(Instrument::Wavetable))->visual,mt,*u);assert(table.range && table.bipolar && table.count==128 && !table.live);float lo=1,hi=0;for(unsigned i=0;i<128;++i){lo=fminf(lo,table.values[i]);hi=fmaxf(hi,table.values[i]);}assert(hi-lo>.3f);assert(fabsf(table.position-27.f/127)<.00001f);
 p->morph_position=.7f;auto morph=ui::engine_visual_data(kMorphVisual,track_at(*p,0,0),*u);assert(morph.position==.7f);
 auto fresh=std::make_unique<Engine>();assert(fresh->stage_project(*p));e->stage_project(*p);u->project_loaded();assert(!u->analysis());

 struct Audit {unsigned errors=0,current=0,pages[kPageDescriptorCount]{},kinds[6]{};} audit;
 view->text_observer=[](const SoftwareCanvas::TextPlacement& p,void* context){auto& a=*static_cast<Audit*>(context);unsigned error=ui::alignment_errors(p);if(error && a.errors++<12)std::fprintf(stderr,"alignment page=%u err=%u x=%d field=%d/%d kind=%u text=%s\n",a.current,error,p.x,p.field_x,p.field_w,unsigned(p.kind),p.text);if(p.band_h)++a.pages[a.current];++a.kinds[unsigned(p.kind)];};view->text_observer_context=&audit;
 for(unsigned mode=0;mode<kPageDescriptorCount;++mode){audit.current=mode;u->set_mode(UiMode(mode));u->notify(UiNotice::None);view->invalidate();view->draw(*p,*u);assert(audit.pages[mode]);}assert(!audit.errors && audit.kinds[unsigned(ui::TextKind::Hero)] && audit.kinds[unsigned(ui::TextKind::ValueNumber)]);
 u->set_mode(UiMode::Library);u->browser().library_instrument=Instrument::Unknown;u->browser().count=0;view->invalidate();view->draw(*p,*u);
 // A completed empty inspection must repaint READING into the empty state.
 u->set_mode(UiMode::Synth);assert(u->toggle_source_select());u->browser().count=0;view->invalidate();view->draw(*p,*u);auto reading=roi(*view,1);u->take_file_action();view->draw(*p,*u);assert(reading!=roi(*view,1));
 // A declared waveform/recipe occupies a real area, including while idle.
 widgets->fill(0,0,0,480,272,widgets->theme.background);widgets->visual_element(0,24,82,430,118,engine_descriptor(unsigned(Instrument::Wavetable))->visual,table,widgets->theme.accent);unsigned area=0;auto brightness=[](uint32_t v){return int((v>>16)&255)+int((v>>8)&255)+int(v&255);};for(int y=108;y<184;++y)for(int x=24;x<454;++x)area+=brightness(widgets->pixels[0][y*480+x])>brightness(widgets->theme.surface)+30;assert(area>2000);
 // Check text actually drawn on each LCD, including the idle relative-position display.
 {
  auto song=std::make_unique<ProjectState>();make_empty_project(*song);song->tracks[0].instrument=Instrument::TapeMicrosound;
  song->tracks[0].engine_parameters[0]=.75f;
  song->tracks[0].engine_parameters[1]=.5f;
  auto engine=std::make_unique<Engine>();auto ui=std::make_unique<Performance>(*engine,*song);ui->set_mode(UiMode::Synth);
  struct Labels {bool speed=false,grain=false,relative=false,master=false,lane=false;} seen;
  view->text_observer_context=&seen;
  view->text_observer=[](const SoftwareCanvas::TextPlacement& item,void* context){
   auto& out=*static_cast<Labels*>(context);
   if(item.side==0){
    out.speed|=!std::strcmp(item.text,"1.00 x");out.grain|=!std::strcmp(item.text,"21.3 ms");out.master|=!std::strcmp(item.text,"Master");out.lane|=!std::strcmp(item.text,"Sample");
   }else out.relative|=!std::strcmp(item.text,"50%");
  };
  view->invalidate();view->draw(*song,*ui);assert(seen.speed && seen.grain && seen.relative);
  assert(ui->soft_key(3));view->invalidate();view->draw(*song,*ui);assert(seen.master && seen.lane);
  view->text_observer=nullptr;view->text_observer_context=nullptr;
 }
 // Compare only the DETAILS plot pixels so a changing caption cannot pass this test.
 {
  auto song=std::make_unique<ProjectState>();make_empty_project(*song);
  auto& track=song->tracks[0];track.instrument=Instrument::Wavetable;
  auto& v=track.wavetable.values;v[0]=42.25f;v[WavetableWarpMode]=1;
  v[WavetableWarpAmount]=.9f;v[WavetablePmRatio]=4;v[WavetablePmAmount]=1;
  auto engine=std::make_unique<Engine>();assert(engine->stage_project(*song));
  auto controls=std::make_unique<Performance>(*engine,*song);controls->project_loaded();
  controls->set_mode(UiMode::Synth);assert(controls->soft_key(3));controls->notify(UiNotice::None);
  unsigned elapsed=0;
  auto settle=[&](){for(unsigned i=0;i<200;++i){
   engine->render(block,48);controls->animate(++elapsed);controls->poll();
  }};
  auto plot=[&](){view->draw(*song,*controls);uint64_t hash=1469598103934665603ull;
   for(int y=108;y<182;++y)for(int x=24;x<454;++x)hash=(hash^view->pixels[1][y*480+x])*1099511628211ull;
   return hash;
  };
  settle();const auto idle=plot();
  Command key{CommandType::MidiInput,0,60,0x90};key.scalar=110;
  assert(engine->submit(key));settle();assert(controls->visual().note[0]==60 && plot()==idle);
  key.step=127;assert(engine->submit(key));settle();
  const auto& frame=controls->visual();const auto map=frame.wavetable_map[0];
  assert(frame.note[0]==127 && frame.envelope[0]>0 && map.pm==0 && map.warp>0 && map.warp<.5f);
  const auto high=plot();assert(high!=idle);
  // At note 127 the second sync harmonic is above Nyquist. The expected
  // curve has just the fundamental, weighted by the fractional sync mix.
  assert(map.spectral && map.step>.25f && map.mode==1 && 3*map.warp<1);
  const auto* a=kWavetableData[42][6];const auto* b=kWavetableData[43][6];
  const float c=a[0]+.25f*(b[0]-a[0]),sine=a[64]+.25f*(b[64]-a[64]);
  const auto levels=wavetable_extended_levels(map);
  for(unsigned i=0;i<128;++i){
   const float phase=float(i)/127,angle=6.283185307f*phase;
   const float expected=(1-3*map.warp)*(c*cosf(angle)+sine*sinf(angle))/32767.f;
   const float actual=wavetable_spectral_sample(map,map.step,phase,phase*map.ratio,v[0],levels.mip,levels.blend);
   assert(fabsf(expected-actual)<.0001f);
  }
  // High-note PM is already bandwidth-limited to zero. Removing its knob
  // amount must leave the complete played-pitch curve pixel-identical.
  Command dry_pm{CommandType::SetEngineParameter,0,0,0};dry_pm.parameter=WavetablePmAmount;dry_pm.scalar=0;
  v[WavetablePmAmount]=0;assert(engine->submit(dry_pm));settle();assert(plot()==high);
  // Restore the original control for the idle C4 reference.
  v[WavetablePmAmount]=1;
  // With a stale snapshot the unchanged knobs once again preview C4.
  controls->animate(elapsed+350);assert(!controls->visual_fresh() && plot()==idle);
  // At C4 the same effective controls admit more source harmonics.
  v[WavetableWarpAmount]=map.warp;v[WavetablePmAmount]=0;
  view->invalidate();assert(plot()!=high);
 }
 // Exercise every registered engine through the same 4-D push used on hardware.
 for(unsigned i=0;i<instrument_count();++i){
  mt.instrument=Instrument(i);
  auto engine=std::make_unique<Engine>();auto controls=std::make_unique<Performance>(*engine,*models);
  controls->set_mode(UiMode::Synth);
  if(mt.instrument==Instrument::Empty || mt.instrument==Instrument::ExternalMidi){
   assert(!controls->synth_monitor_available() && !controls->encoder_push());continue;
  }
  assert(controls->synth_monitor_available());
  for(auto mode:{Performance::SynthMonitor::Scope,Performance::SynthMonitor::Spectrum,Performance::SynthMonitor::Engine}){
   assert(controls->encoder_push() && controls->synth_monitor()==mode);
   view->draw(*models,*controls);
  }
 }
 {
  mt.instrument=Instrument::Chimera;
  auto engine=std::make_unique<Engine>();auto controls=std::make_unique<Performance>(*engine,*models);
  controls->set_mode(UiMode::Synth);
  const auto target=controls->synth_fine_target(0);assert(target==engine_target(Instrument::Chimera,ChimeraTongueX));
  const float initial=controls->knob_value(0);
  controls->control(10,0x80);assert(controls->encoder(1) && controls->selected_track()==0);
  assert(fabsf(controls->knob_value(0)-initial-target_descriptor(target)->step*.1f)<.00001f);
  controls->control(10,0xc0);assert(!controls->encoder(1) && controls->selected_track()==0);
  controls->control(10,0x00);assert(controls->encoder(1) && controls->selected_track()==1);
 }
 std::puts("Wave8: descriptor coverage, endpoint interpolation, six themed primitives, live/idle hero ROI, stale selection/generation and Morph fallback passed");
}
