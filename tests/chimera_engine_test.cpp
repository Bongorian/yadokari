#include "engine.h"
#include "chimera_pi4_profile.h"
#include "project_codec.h"
#include "note_transform.h"
#include "ui_renderer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace groove;

static void note(Engine& engine,unsigned track,unsigned pitch,bool on){
 Command input{CommandType::MidiInput,uint8_t(track),uint8_t(pitch),uint16_t(on?0x90:0x80)};
 input.scalar=on?100:0;
 assert(engine.submit(input));
}

static float render(Engine& engine,unsigned frames,AudioVisualFrame& visual){
 assert(frames%24==0);
 float peak=0;
 for(unsigned i=0;i<frames;i+=24){
  float pcm[48];
  engine.render(pcm,24);
  for(float sample:pcm){assert(std::isfinite(sample));peak=std::fmax(peak,std::fabs(sample));}
  while(engine.pop_visual(visual)){}
 }
 return peak;
}

static uint64_t cutaway_pixels(const UiRenderer& display){
 uint64_t signature=1469598103934665603ull;
 for(unsigned y=103;y<200;++y)for(unsigned x=24;x<281;++x){
  signature=(signature^display.pixels[1][y*480+x])*1099511628211ull;
 }
 return signature;
}

// Exercise control-side clock loss while a real voice is held. Also reject
// an unqualified composite before its otherwise playable leaf can start.
static void pi4_model_admission(){
 const auto original=hardware::active_profile;
 hardware::set_active_profile(hardware::decode((1u<<23)|(5u<<20)|(0x11u<<4)|5u));
 static_assert(kPi4ChimeraModels==0x7f);
 hardware::publish_pi4_chimera_models(kPi4ChimeraModels);
 for(unsigned i=0;i<7;++i){
  const unsigned model=1u<<i;
  assert(chimera_refusal(1,0,true,model)==VoiceRefusal::None);
  assert(chimera_refusal(2,0,true,model)==VoiceRefusal::Unison);
  assert(chimera_refusal(1,4,true,model)==VoiceRefusal::None);
  assert(chimera_refusal(1,5,true,model)==VoiceRefusal::Talk);
 }
 hardware::publish_pi4_chimera_models(0);
 constexpr unsigned bird=1u<<3;
 assert(chimera_refusal(1,0,true,bird)==VoiceRefusal::Board);
 hardware::publish_pi4_chimera_models(bird);
 assert(chimera_refusal(1,0,true,bird)==VoiceRefusal::None);
 assert(chimera_refusal(1,0,true,1)==VoiceRefusal::Model);
 assert(chimera_refusal(2,0,true,bird)==VoiceRefusal::Unison);
 assert(chimera_refusal(1,1,true,bird)==VoiceRefusal::Talk);
 auto song=std::make_unique<ProjectState>();make_empty_project(*song);
 auto& source=song->tracks[0];source.instrument=Instrument::Chimera;
 source.chimera.values[ChimeraProgram-kChimeraMacroCount]=ChimeraBestiary;
 source.chimera.values[ChimeraSpecies-kChimeraMacroCount]=0;
 auto& layer=song->tracks[1];layer.instrument=Instrument::Layer;layer.layer.count=2;
 layer.layer.parts[0].sound.instrument=Instrument::Acid;
 layer.layer.parts[1].sound.instrument=Instrument::Chimera;
 auto& playable=song->tracks[2];playable.instrument=Instrument::Layer;playable.layer=layer.layer;
 playable.layer.parts[1].sound.chimera=source.chimera;
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*song));
 AudioVisualFrame visual{};render(*engine,24,visual);
 note(*engine,1,60,true);assert(render(*engine,480,visual)==0 && !engine->active_tracts());
 note(*engine,0,60,true);assert(render(*engine,4800,visual)>0 && engine->active_tracts()==1);
 hardware::publish_pi4_chimera_models(0);
 render(*engine,24,visual);assert(!engine->active_tracts());
 note(*engine,0,60,true);render(*engine,24,visual);assert(!engine->active_tracts());
 hardware::publish_pi4_chimera_models(bird);
 note(*engine,2,60,true);
 assert(render(*engine,4800,visual)>0 && engine->active_tracts()==1 && engine->poly_note_count(2)==2);
 hardware::publish_pi4_chimera_models(0);
 render(*engine,24,visual);
 assert(!engine->active_tracts() && !engine->poly_note_count(2));
 hardware::set_active_profile(original);
}
static void talk_editor(){
 auto song=std::make_unique<ProjectState>();make_empty_project(*song);
 auto& t=song->tracks[0];t.instrument=Instrument::Chimera;
 t.insert_fx[0]=t.insert_fx[4]=kTalkFx;
 t.insert_fx[3]=1;t.insert_fx[7]=.7f;t.insert_disabled=1;
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*song));
 AudioVisualFrame visual{};render(*engine,48,visual);
 auto ui=std::make_unique<Performance>(*engine,*song);
 ui->set_mode(UiMode::Perform);assert(ui->open_vocoder() && ui->soft_key(6));
 assert(ui->vowel_voice() && ui->soft_selected(3) && !ui->vowel_target(3));
 assert(ui->soft_key(5) && !ui->vowel_voice() && ui->soft_selected(5));
 assert(ui->knob(4,6000) && ui->knob_value(4)==6 && t.insert_fx[4]==talk_type(6,false));
 assert(ui->knob(5,1000) && ui->knob_value(5)==1 && t.insert_fx[4]==talk_type(6,true));
 assert(ui->vowel_ready() && ui->vowel_target(0)==99 && ui->vowel_target(1)==100);
 assert(ui->vowel_target(3)==101 && !std::strcmp(ui->knob_label(3),"TALK MIX"));
 assert(ui->knob(3,-5000) && std::fabs(t.insert_fx[7]-.6f)<.0001f && t.insert_fx[3]==1);
 assert(ui->soft_key(3) && ui->vowel_voice() && !ui->soft_selected(5) && t.insert_disabled==1);
 assert(ui->soft_key(5) && ui->soft_key(6) && t.insert_disabled==3 && ui->vowel_voice());
 assert(ui->soft_key(5) && t.insert_disabled==1 && std::fabs(t.insert_fx[7]-.6f)<.0001f);
 assert(t.insert_fx[4]==talk_type(6,true) && ui->vowel_ready());
 assert(ui->knob(5,-1000) && t.insert_fx[4]==talk_type(6,false));
 assert(ui->select_track(1));
 assert(!ui->vowel_ready() && !ui->knob(3,-1000) && !*ui->knob_label(3));
 auto& other=song->tracks[1];other.instrument=Instrument::DrumKit;
 other.insert_fx[0]=other.insert_fx[4]=kTalkFx;other.insert_disabled=1;
 other.insert_fx[3]=other.insert_fx[7]=1;
 ui->select_vowel_target();
 assert(ui->vowel_ready() && ui->vocoder_slot()==1 && ui->soft_selected(5));
 assert(ui->soft_key(4) && ui->soft_selected(4) && ui->vowel_target(3)==97);
 assert(ui->knob(3,-1000) && std::fabs(other.insert_fx[3]-.98f)<.0001f);
 // The 16 sections drawn on the screen must produce the same scattering
 // coefficients as the DSP, including the interpolated front vowel.
 for(float y:{0.f,.25f,.5f,1.f}){
  float a[16],r[16];TalkShape shape;
  TalkShape::areas(.8f,y,a);shape.update(.8f,y,r,1);
  for(unsigned i=1;i<16;++i){
   assert(a[i]>0 && std::fabs(r[i-1]-(a[i-1]-a[i])/(a[i-1]+a[i]))<1e-6f);
  }
 }
}
static void talking_kit(){
 auto song=std::make_unique<ProjectState>();make_empty_project(*song);
 auto kit=track_at(*song,0,0);kit.instrument=Instrument::DrumKit;kit.length=4;
 kit.kit.pads[0].sample[0]=0;
 for(unsigned s=0;s<4;++s){kit.kit.steps[0][s].enabled=true;kit.kit.steps[0][s].velocity=110;}
 std::vector<int16_t> strike(4800);uint32_t noise=1;
 for(unsigned i=0;i<strike.size();++i){noise=1664525*noise+1013904223;strike[i]=int16_t((int(noise>>16)-32768)*(1.f-float(i)/strike.size()));}
 WavView samples[kSampleAssets]{};
 samples[0]={reinterpret_cast<const uint8_t*>(strike.data()),unsigned(strike.size()),48000,1,16,1};
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*song,samples));
 float frame[48]{};engine->render(frame,0);auto ui=std::make_unique<Performance>(*engine,*song);
 ui->set_mode(UiMode::Perform);ui->set_shift(true);assert(ui->soft_key(7));ui->set_shift(false);
 assert(ui->soft_key(3) && ui->vowel_page() && ui->soft_key(4));
 assert(ui->arm_note_record(true) && ui->play());
 auto pump=[&](){engine->render(frame,24);ui->poll();};
 const unsigned pads[]={12,3,0,15};
 for(unsigned step=0;step<4;++step){
  unsigned n=0;do{pump();assert(++n<1000);}while(!ui->playing() || ui->position(0)!=step);
  assert(ui->pad(pads[step],0x10,3200) && ui->pad(pads[step],0x20,0));pump();
  const auto& locks=kit.steps[step].locks;
  assert(locks[0].enabled && locks[0].id==95 && locks[1].id==96 && locks[2].id==261);
 }
 assert(ui->stop());pump();ui.reset();engine.reset();
 ChunkBuffer bytes;assert(encode_project_buffer(bytes,*song));
 auto copy=std::make_unique<ProjectState>();ChunkSource packet{bytes.data,bytes.size};assert(decode_project(packet,*copy));
 auto playback=[&](ProjectState& score){
  auto player=std::make_unique<Engine>();assert(player->stage_project(score,samples));
  player->render(frame,0);assert(player->submit({CommandType::Start,0,0,0}));
  std::vector<float> pcm(48000);for(unsigned i=0;i<pcm.size();i+=48)player->render(&pcm[i],24);
  return pcm;
 };
 auto recorded=playback(*song);assert(recorded==playback(*copy));
 for(auto& step:copy->patterns[0].tracks[0].steps)for(auto& lock:step.locks)lock.enabled=false;
 auto plain=playback(*copy);double delta=0;for(unsigned i=0;i<plain.size();++i){assert(std::isfinite(recorded[i]));delta+=std::fabs(plain[i]-recorded[i]);}
 assert(delta>1);std::printf("TALK kit: four performed steps replayed bit-identically after save, lock/no-lock PCM difference %.3f\n",delta);
}
// Compare the actual stereo stream, including the release, with an identical
// pass in which the performer never pressed PREVIEW.
static void denied_preview_pcm(){
 auto song=std::make_unique<ProjectState>();
 make_empty_project(*song);
 song->tracks[0].instrument=Instrument::Acid;
 for(unsigned t=1;t<=4;++t)song->tracks[t].insert_fx[0]=kTalkFx;
 auto preset=std::make_unique<SoundState>();
 preset->instrument=Instrument::Chimera;
 WavView views[kSampleAssets]{};
 auto play=[&](bool audition){
  auto engine=std::make_unique<Engine>();
  assert(engine->stage_project(*song));
  float frame[48]{};
  engine->render(frame,0);
  assert(engine->submit({CommandType::Start,0,0,0}));
  note(*engine,0,49,true);
  std::vector<float> output;float peak=0;
  for(unsigned block=0;block<160;++block){
   if(audition && (block==32 || block==64)){
    preset->chimera.values[ChimeraUnison-kChimeraMacroCount]=block==32?2:1;
    preset->fx.present=block==64;
    preset->fx.inserts[0]=kTalkFx;
    assert(engine->preview_preset(0,*preset,views,song->assets,0,block));
   }
   if(block==120)note(*engine,0,49,false);
   engine->render(frame,24);
   if(audition && (block==32 || block==64)){
    assert(engine->preview_state()==2*block);
    assert(engine->preview_refusal()==(block==32?(4u<<8)|unsigned(VoiceRefusal::Unison):(5u<<8)|unsigned(VoiceRefusal::Talk)));
   }
   for(float x:frame)peak=std::fmax(peak,std::fabs(x));
   output.insert(output.end(),frame,frame+48);
  }
  assert(peak>.001f);return output;
 };
 const auto reference=play(false);assert(reference==play(true));
 std::puts("Refused UNISON 2 and fifth TALK preset: 3840 frames match uninterrupted playback");
}
static void manual_talk_guard(){
 auto song=std::make_unique<ProjectState>();make_empty_project(*song);
 auto& layer=song->tracks[0];layer.instrument=Instrument::Layer;layer.layer.count=2;
 layer.layer.parts[0].sound.instrument=Instrument::Chimera;
 layer.layer.parts[1].sound.instrument=Instrument::Acid;
 for(unsigned t=1;t<=4;++t)song->tracks[t].insert_fx[0]=kTalkFx;
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*song));
 float block[48];engine->render(block,0);
 auto ui=std::make_unique<Performance>(*engine,*song);
 auto pump=[&](){for(unsigned i=0;i<210;++i){engine->render(block,24);ui->poll();}};
 assert(ui->select_track(1));note(*engine,0,60,true);pump();
 assert(ui->visual().chimera_mix.tracts==1 && ui->visual().chimera_mix.talk==4);
 assert(!ui->set_parameter(group_fx_id(2,4),kTalkFx));
 assert(ui->erase_confirmation() && ui->modal_cancel());
 assert(song->routing.groups[2].insert_fx[4]==0 && engine->active_tracts()==1);
 for(bool accept:{false,true}){
  assert(!ui->set_parameter(98,kTalkFx));
  assert(ui->erase_confirmation() && !std::strcmp(ui->erase_title(),"TALK STOPS T01 LAYER. APPLY?"));
  assert(song->tracks[1].insert_fx[4]==0 && engine->active_tracts()==1);
  assert(accept?ui->modal_accept():ui->modal_cancel());pump();
  assert(engine->active_tracts()==(accept?0u:1u));
 }
 const auto& mix=ui->visual().chimera_mix;
 assert(mix.last_stopped==0 && mix.last_stop_talk==5);
 // The VOWELS shortcut installs a type, two controls, wet level and enable
 // in one edit. Cancellation must leave the entire bypassed strip untouched.
 auto& carrier=song->tracks[1];carrier.insert_disabled=2;
 carrier.insert_fx[4]=0;carrier.insert_fx[5]=.17f;carrier.insert_fx[6]=.21f;carrier.insert_fx[7]=0;
 assert(engine->stage_project(*song));ui->project_loaded();pump();
 ui->set_mode(UiMode::Perform);ui->set_shift(true);assert(ui->soft_key(7));ui->set_shift(false);
 assert(ui->soft_key(3) && ui->vowel_page());assert(ui->select_track(1));
 note(*engine,0,60,true);pump();
 const unsigned old_slot=ui->vocoder_slot();
 assert(ui->use_vocoder(1) && ui->erase_confirmation() && ui->modal_cancel());
 assert(ui->vocoder_slot()==old_slot);
 assert(carrier.insert_fx[4]==0 && carrier.insert_fx[5]==.17f && carrier.insert_disabled==2);
 assert(ui->use_vocoder(1) && ui->erase_confirmation() && ui->modal_accept());pump();
 assert(carrier.insert_fx[4]==kTalkFx && carrier.insert_fx[5]==.5f && carrier.insert_fx[6]==.5f &&
        carrier.insert_fx[7]==1 && !carrier.insert_disabled && engine->active_tracts()==0);
 std::puts("Fifth manual TALK on another track: cancel preserves Layer; accept retires whole Layer and records cause");
}
static void mixed_admission(){
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 auto& layer=p->tracks[0];layer.instrument=Instrument::Layer;layer.layer.count=2;
 auto& voice=layer.layer.parts[0];voice.sound.instrument=Instrument::Chimera;
 voice.fx.present=true;voice.fx.inserts[0]=kTalkFx;voice.fx.inserts[3]=.8f;
 layer.layer.parts[1].sound.instrument=Instrument::Acid;
 auto& group=p->routing.groups[0];group.insert_fx[0]=group.insert_fx[4]=kTalkFx;
 p->tracks[1].insert_fx[0]=kTalkFx;
 auto e=std::make_unique<Engine>();AudioVisualFrame frame{};
 assert(e->stage_project(*p));render(*e,240,frame);
 note(*e,0,60,true);assert(render(*e,2400,frame)>.001f && e->active_tracts()==1);
 Command change{CommandType::SetParameter,1,0,0};change.parameter=98;change.scalar=kTalkFx;
 assert(e->submit(change));render(*e,2400,frame);
 assert(!e->active_tracts() && render(*e,2400,frame)==0);
 note(*e,0,67,true);assert(render(*e,2400,frame)==0 && !e->active_tracts());
 change.scalar=0;assert(e->submit(change));render(*e,480,frame);
 note(*e,0,67,true);assert(render(*e,2400,frame)>.001f && e->active_tracts()==1);
}
static void wave_two(){
 const auto original_profile=hardware::active_profile;
 auto song=std::make_unique<ProjectState>();make_empty_project(*song);
 auto& source=song->tracks[0];source.instrument=Instrument::Chimera;
 song->tracks[1].instrument=Instrument::DrumKit;
 constexpr char phrase[]="60\ta\n61\ti\n";
 source.chimera_phrase.size=sizeof phrase-1;
 std::memcpy(source.chimera_phrase.data,phrase,sizeof phrase-1);
 auto& ensemble=source.chimera.values[ChimeraUnison-kChimeraMacroCount];
 source.chimera.values[ChimeraTalkOutput-kChimeraMacroCount]=2;
 for(unsigned board:{0x11u,0x17u}){
  hardware::set_active_profile(hardware::decode((1u<<23)|(board<<4)));
  auto engine=std::make_unique<Engine>();AudioVisualFrame visual{};
  ensemble=4;
  assert(engine->stage_project(*song));render(*engine,24,visual);
  note(*engine,0,60,true);
  const float peak=render(*engine,4800,visual);
  if(board==0x11){
   assert(engine->active_tracts()==0 && peak==0);
   auto& track=song->tracks[2];track.instrument=Instrument::Layer;track.layer.count=2;
   for(unsigned i=0;i<2;++i)track.layer.parts[i].sound.instrument=Instrument::Chimera;
   auto& part=track.layer.parts[0];
   part.sound.chimera.values[ChimeraUnison-kChimeraMacroCount]=2;
   part.fx.present=true;part.fx.inserts[0]=kTalkFx;part.fx.inserts[3]=1;
   assert(layer_part_cost(part)==2*engine_voice_cost(Instrument::Chimera,0)+fx_descriptor(kTalkFx)->cost);
   assert(engine->stage_project(*song));render(*engine,24,visual);
   note(*engine,2,60,true);render(*engine,240,visual);assert(engine->active_tracts()==0);
   part.sound.chimera.values[ChimeraUnison-kChimeraMacroCount]=1;
   assert(engine->stage_project(*song));render(*engine,24,visual);
   note(*engine,2,60,true);assert(render(*engine,2400,visual)==0 && engine->active_tracts()==0);
   track.instrument=Instrument::Empty;continue;
  }
  assert(engine->active_tracts()==0 && peak==0);
  ensemble=1;
  assert(engine->stage_project(*song));render(*engine,24,visual);
  note(*engine,0,60,true);assert(render(*engine,2400,visual)>.001f && engine->talk_following(1));
  note(*engine,0,64,true);render(*engine,240,visual);
  assert(engine->active_tracts()==1);
  ensemble=1;
  auto ui=std::make_unique<Performance>(*engine,*song);
  ui->set_mode(UiMode::Perform);assert(ui->open_vocoder() && ui->soft_key(6) && ui->vowel_voice());
  assert(ui->pad(0,0x10,4095) && ui->pad(0,0x20,0));
  assert(source.engine_parameters[0]==0 && source.engine_parameters[1]==1);
  ui->set_shift(true);assert(ui->pad(15,0x10,4095) && ui->pad(15,0x20,0));ui->set_shift(false);
  auto& locks=song->patterns[0].tracks[0].steps[ui->selected_step()].locks;
  assert(locks[0].enabled && locks[0].id==engine_target(Instrument::Chimera,0) && locks[0].value==1);
  assert(locks[1].enabled && locks[1].value==0 && locks[2].enabled && locks[2].value==8);
  auto& program=source.chimera.values[ChimeraProgram-kChimeraMacroCount];
  const auto original=program;
  program=ChimeraBestiary;
  assert(!std::strcmp(ui->knob_label(0),"DRIVE") && !std::strcmp(ui->knob_label(1),"TENSION"));
  assert(ui->vowel_target(2)==engine_target(Instrument::Chimera,ChimeraBreath));
  assert(ui->pad(5,0x10,2048) && ui->pad(5,0x20,0));
  assert(std::fabs(source.engine_parameters[4]-2048.f/4095)<.001f);
  assert(std::fabs(ui->knob_normalized(2)-source.engine_parameters[4])<.001f);
  ui->set_shift(true);assert(ui->pad(15,0x10,3072) && ui->pad(15,0x20,0));ui->set_shift(false);
  bool pressure_lock=false;
  for(const auto& lock:locks)if(lock.enabled && lock.id==engine_target(Instrument::Chimera,ChimeraBreath))
   pressure_lock=std::fabs(lock.value-3072.f/4095)<.001f;
  assert(pressure_lock && locks[2].value==8);
  program=original;
  assert(ui->select_track(1));assert(ui->soft_key(4) && ui->vowel_ready() && !ui->vowel_voice());
  assert(ui->pad(3,0x10,4095) && ui->pad(3,0x20,0));
  assert(song->tracks[1].insert_fx[0]==kTalkFx && song->tracks[1].insert_fx[1]==1 && song->tracks[1].insert_fx[2]==1);
  assert(engine->stage_project(*song));render(*engine,48,visual);
  assert(engine->submit({CommandType::LaunchScene,0,0,0}));render(*engine,240,visual);
  assert(engine->active_tracts()==0 && engine->scene_duck_gain()==1);
  source.chimera.values[ChimeraSceneSpeak-kChimeraMacroCount]=1;
  assert(engine->stage_project(*song));render(*engine,48,visual);
  assert(engine->submit({CommandType::LaunchScene,0,0,1}));assert(render(*engine,2400,visual)>.0001f);
  assert(engine->active_tracts()==1 && engine->scene_duck_gain()<.8f && engine->talk_following(1));
  render(*engine,48000,visual);assert(engine->active_tracts()==0 && engine->scene_duck_gain()==1);
 }
 hardware::set_active_profile(original_profile);
 std::puts("Wave 2: physical vowel controls and locks, calibrated tract admission, follow, scene speech and duck release passed");
}
int main(){
 pi4_model_admission();talk_editor();talking_kit();wave_two();
 hardware::set_active_profile(hardware::decode((1u<<23)|(0x17u<<4)));
 denied_preview_pcm();manual_talk_guard();mixed_admission();
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 project->tracks[0].instrument=project->tracks[1].instrument=Instrument::Chimera;
 project->tracks[0].engine_parameters[0]=.61f;
 project->tracks[0].engine_parameters[4]=.67f;
 ChunkBuffer encoded;
 assert(encode_project_buffer(encoded,*project));
 auto restored=std::make_unique<ProjectState>();
 ChunkSource input{encoded.data,encoded.size,0};
 assert(decode_project(input,*restored));
 assert(restored->tracks[0].instrument==Instrument::Chimera);
 assert(restored->tracks[0].engine_parameters[0]==.61f && restored->tracks[0].engine_parameters[4]==.67f);
 restored->ui.motion=0;

 auto engine=std::make_unique<Engine>();
 assert(engine->stage_project(*restored));
 AudioVisualFrame visual{};
 engine->visual_focus(0);
 assert(render(*engine,4800,visual)==0);
 assert(visual.chimera_available && !visual.chimera_live && visual.chimera.gate==0);
 const auto rest=visual.chimera;
 note(*engine,0,57,true);
 assert(render(*engine,9600,visual)>.001f);
 assert(visual.chimera.gate>.2f && !visual.invalid_audio);
 assert(std::fabs(visual.chimera.tongue[12].x-rest.tongue[12].x)>.01f);

 auto ui=std::make_unique<Performance>(*engine,*restored);
 float pcm[48];
 for(unsigned i=0;i<120;++i){engine->render(pcm,24);ui->poll();}
 assert(ui->visual_fresh() && ui->visual().chimera_live && ui->visual().chimera.gate>.2f);
 auto display=std::make_unique<UiRenderer>();
 unsigned landmarks=0;
 display->text_observer=[](const SoftwareCanvas::TextPlacement& text,void* context){
  if(text.side!=1)return;
  const char* names[]={"VOCAL TRACT","NASAL","TONGUE","LIPS","GLOTTIS","LIVE","REST SHAPE","CONTACT"};
  for(unsigned i=0;i<sizeof names/sizeof *names;++i)if(!std::strcmp(text.text,names[i]))*static_cast<unsigned*>(context)|=1u<<i;
 };
 display->text_observer_context=&landmarks;
 constexpr UiMode views[]={UiMode::Synth,UiMode::Pad,UiMode::Keyboard,UiMode::Chord,UiMode::Step};
 uint64_t sounding[5]{};
 auto draw_cutaway=[&](UiMode mode,bool contact=false){
  ui->set_mode(mode);
  landmarks=0;
  display->draw(*restored,*ui);
  assert(landmarks==(31u|(ui->visual().chimera_live?32u:64u)|(contact?128u:0u)));
  return cutaway_pixels(*display);
 };
 for(unsigned i=0;i<5;++i)sounding[i]=draw_cutaway(views[i]);
 ui->set_mode(UiMode::Synth);
 assert(ui->knob_parameter(0)==engine_target(Instrument::Chimera,0));
 // Move the tongue into contact and back while the same note is sounding.
 for(float height:{.98f,.50f}){
  assert(ui->set_parameter(engine_target(Instrument::Chimera,ChimeraTongueY),height));
  for(unsigned i=0;i<800;++i){engine->render(pcm,24);ui->poll();}
  assert(ui->visual().chimera_live);
  draw_cutaway(UiMode::Synth,height>.50f);
 }

 note(*engine,0,57,false);
 for(unsigned i=0;i<300;++i){engine->render(pcm,24);ui->poll();}
 assert(ui->visual_fresh() && !ui->visual().chimera_live && ui->visual().chimera.gate==0);
 for(unsigned i=0;i<5;++i)assert(draw_cutaway(views[i])!=sounding[i]);
 const auto idle=draw_cutaway(UiMode::Synth);
 assert(ui->dispatch({ControllerInput::Type::KnobTouch,0,1}));
 display->draw(*restored,*ui);
 assert(cutaway_pixels(*display)!=idle);
 assert(ui->dispatch({ControllerInput::Type::KnobTouch,0,0}));

 note(*engine,0,57,true);
 assert(render(*engine,4800,visual)>.001f);
 engine->visual_focus(1);
 note(*engine,1,67,true);
 assert(render(*engine,4800,visual)>.001f);
 assert(visual.chimera.gate>0.2f);
 note(*engine,0,57,false);
 render(*engine,4800,visual);
 assert(render(*engine,4800,visual)>.001f);
 note(*engine,1,67,false);render(*engine,4800,visual);

 note(*engine,1,67,true);
 assert(render(*engine,4800,visual)>.001f && visual.chimera.gate>.2f);
 assert(engine->submit({CommandType::Panic,0,0,0}));
 assert(render(*engine,4800,visual)==0 && visual.chimera.gate==0);

 // The physical pad reports enter the same transport path used by the MK3.
 assert(ui->select_track(0));
 for(UiMode mode:{UiMode::Pad,UiMode::Keyboard,UiMode::Chord}){
  ui->set_mode(mode);
  assert(ui->pad(12,0x10,3600));
  assert(render(*engine,4800,visual)>.001f);
  assert(ui->pad(12,0x20,0));
  render(*engine,4800,visual);ui->poll();
 }
 auto last_note=[&](){
  EngineEvent event{};
  unsigned last=255;
  while(engine->pop_event(event))if(event.type==EngineEventType::Note && event.track==0)last=event.value;
  return last;
 };
 for(auto mode:{ChimeraMono,ChimeraLegato}){
  restored->tracks[0].chimera.values[ChimeraVoiceMode-kChimeraMacroCount]=mode;
  assert(engine->stage_project(*restored));render(*engine,24,visual);
  note(*engine,0,60,true);render(*engine,240,visual);assert(last_note()==60);
  note(*engine,0,67,true);render(*engine,240,visual);assert(last_note()==67);
  note(*engine,0,67,false);render(*engine,240,visual);assert(last_note()==60);
  note(*engine,0,60,false);render(*engine,4800,visual);last_note();
 }
 restored->patterns[0].tracks[0].steps[0].enabled=true;
 restored->patterns[0].tracks[0].steps[0].chord[0]=64;
 restored->patterns[0].tracks[0].steps[0].chord[1]=67;
 assert(engine->stage_project(*restored));render(*engine,24,visual);
 assert(engine->submit({CommandType::Start,0,0,0}));
 assert(render(*engine,4800,visual)>.001f && last_note()==67);
 assert(engine->submit({CommandType::Stop,0,0,0}));
 render(*engine,24,visual);

 // Every engine-specific detail has a physical knob; the macro ids stay first.
 ui->set_mode(UiMode::Synth);
 assert(ui->soft_key(2));
 for(unsigned i=0;i<8;++i)assert(ui->knob_parameter(i)==engine_target(Instrument::Chimera,ChimeraTipX+i));
 assert(ui->soft_key(2));
 for(unsigned i=0;i<6;++i)assert(ui->knob_parameter(i)==engine_target(Instrument::Chimera,ChimeraVelum+i));
 assert(ui->soft_key(3));
 for(unsigned i=0;i<6;++i)assert(ui->knob_parameter(i)==engine_target(Instrument::Chimera,ChimeraBody+i));
 assert(ui->knob_parameter(6)==engine_target(Instrument::Chimera,ChimeraProgram));
 assert(ui->knob_parameter(7)==engine_target(Instrument::Chimera,ChimeraSpecies));
 auto& details=restored->tracks[0].chimera;
 for(unsigned i=0;i<kChimeraDetailCount;++i)details.values[i]=kChimeraDetails[i].maximum;
 encoded.clear();
 assert(encode_project_buffer(encoded,*restored));
 auto details_restored=std::make_unique<ProjectState>();
 ChunkSource detail_source{encoded.data,encoded.size,0};
 assert(decode_project(detail_source,*details_restored));
 assert(std::memcmp(&details,&details_restored->tracks[0].chimera,sizeof details)==0);
 SoundState captured;snapshot_sound(captured,track_at(static_cast<const ProjectState&>(*details_restored),0,0));
 assert(std::memcmp(&details,&captured.chimera,sizeof details)==0);
 details=ChimeraState{};

 // Beatbox uses the same dispatch for held pads and steps. A short tap still
 // plays the entire scored transient.
 details.values[ChimeraProgram-kChimeraMacroCount]=ChimeraBeatbox;
 assert(engine->stage_project(*restored));render(*engine,24,visual);
 ui->set_mode(UiMode::Pad);
 assert(ui->pad(12,0x10,3600));assert(ui->pad(12,0x20,0));
 assert(render(*engine,4800,visual)>.001f);
 assert(render(*engine,14400,visual)<.8f);
 assert(engine->submit({CommandType::Start,0,0,0}));
 assert(render(*engine,4800,visual)>.001f);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);

 const char ipa[]="60\ta\n62\tʃi\n1/2\tka\n2/1\tka\n";
 details.values[ChimeraProgram-kChimeraMacroCount]=ChimeraSing;
 restored->patterns[0].tracks[0].length=2;
 restored->patterns[0].tracks[0].steps[0]=StepState{};
 restored->patterns[0].tracks[0].steps[1].enabled=true;
 restored->patterns[0].tracks[0].steps[1].note=60;
 assert(engine->stage_project(*restored));render(*engine,24,visual);
 assert(!engine->stage_chimera_speech(0,"60\t%\n",5));
 assert(engine->stage_chimera_speech(0,ipa,sizeof ipa-1));
 assert(!engine->stage_chimera_speech(0,ipa,sizeof ipa-1)); // one slot in flight
 float single[2]{};
 auto sing_hit=[&](unsigned maximum,bool check_pickup){
  bool pickup=false;
  for(unsigned i=0;i<maximum;++i){
   engine->render(single,1);
   float age=engine->chimera_sing_time();
   pickup|=age>=0 && age<.055f;
   EngineEvent event{};
   while(engine->pop_event(event))if(event.type==EngineEventType::Note && event.track==0 &&
       event.generation==engine->staged_generation()){
    if(event.value!=60 || std::fabs(age-.060f)>=.001f)
     std::fprintf(stderr,"sing note %u at sample %llu, score time %.7f, pickup %d, frame %u\n",
                  event.value,static_cast<unsigned long long>(event.sample),age,pickup,i);
    assert(event.value==60 && std::fabs(age-.060f)<.001f);
    assert(!check_pickup || pickup);
    return;
   }
  }
  assert(false && "Missing sung step");
 };
 assert(engine->submit({CommandType::Start,0,0,0}));
 render(*engine,3360,visual); // Change tempo after the pickup has started.
 assert(engine->chimera_sing_time()>=0 && engine->chimera_sing_time()<.060f);
 assert(engine->submit({CommandType::SetTempo,0,0,150}));
 sing_hit(5000,true);
 sing_hit(13000,true); // pattern loop
 assert(engine->submit({CommandType::Stop,0,0,0}));engine->render(single,0);
 assert(engine->submit({CommandType::SeekSong,0,0,1}));
 assert(engine->submit({CommandType::Continue,0,2,0}));
 sing_hit(1000,false); // seek starts directly at the vowel
 assert(engine->submit({CommandType::Stop,0,0,0}));engine->render(single,0);

 // An arrangement seek chooses the saved section and its step assignment.
 restored->song.enabled=true;restored->song.loop=true;restored->song.length=2;
 restored->song.sections[0].ticks=kSongTicksPerBeat/4;
 restored->song.sections[0].playing_mask=1;
 restored->song.sections[1].ticks=kSongTicksPerBeat/2;
 restored->song.sections[1].playing_mask=1;
 restored->song.sections[1].patterns[0]=1;
 restored->patterns[1].tracks[0].steps[0].enabled=true;
 restored->patterns[1].tracks[0].steps[0].note=60;
 restored->chimera_ipa[0].size=sizeof ipa-1;
 std::memcpy(restored->chimera_ipa[0].data,ipa,sizeof ipa-1);
 assert(engine->stage_project(*restored));engine->render(single,0);
 assert(engine->submit({CommandType::SeekSong,0,0,1}));
 assert(engine->submit({CommandType::Continue,0,2,0}));
 engine->render(single,1);
 assert(std::fabs(engine->chimera_sing_time()-.060f)<.001f);
 EngineEvent seek_event{};bool correct_section=false;
 while(engine->pop_event(seek_event))if(seek_event.type==EngineEventType::ClipLaunched &&
       seek_event.track==0 && seek_event.value==1)correct_section=true;
 assert(correct_section);
 assert(engine->submit({CommandType::Stop,0,0,0}));engine->render(single,0);
 restored->song=SongState{};

 details.values[ChimeraProgram-kChimeraMacroCount]=ChimeraSpeak;
 restored->chimera_ipa[0].size=sizeof ipa-1;
 std::memcpy(restored->chimera_ipa[0].data,ipa,sizeof ipa-1);
 encoded.clear();
 assert(encode_project_buffer(encoded,*restored));
 ChunkSource ipa_source{encoded.data,encoded.size,0};
 assert(decode_project(ipa_source,*details_restored));
 assert(details_restored->chimera_ipa[0].size==sizeof ipa-1);
 assert(engine->stage_project(*details_restored));render(*engine,24,visual);
 note(*engine,0,62,true);note(*engine,0,62,false);
 assert(render(*engine,8400,visual)>.001f && !visual.invalid_audio);
 assert(render(*engine,24000,visual)<.8f);

 // Portable IPA round-trips as a preset and plays on a different track,
 // from a step sound slot and from an independent Layer leaf.
 auto preset=std::make_unique<ProjectState>();
 make_empty_project(*preset);
 preset->content_kind=ContentKind::Preset;
 preset->tracks[0].instrument=Instrument::Chimera;
 assert(parse_preset_guid("f0123456789abcde0123456789abcdef",preset->tracks[0].preset_identity.guid));
 preset->tracks[0].preset_identity.revision=1;
 preset->tracks[0].preset_identity.origin=PresetOrigin::User;
 preset->tracks[0].chimera.values[ChimeraProgram-kChimeraMacroCount]=ChimeraSing;
 preset->tracks[0].chimera_phrase.size=sizeof ipa-1;
 std::memcpy(preset->tracks[0].chimera_phrase.data,ipa,sizeof ipa-1);
 encoded.clear();
 assert(encode_project_buffer(encoded,*preset));
 ChunkSource preset_source{encoded.data,encoded.size,0};
 assert(decode_project(preset_source,*preset));
 ChunkBuffer old_engine;
 assert(write_track_engn(old_engine,track_at(*preset,0,0),nullptr));
 unsigned version_offset=0;
 for(unsigned i=0;i+12<=old_engine.size;++i)if(!std::memcmp(old_engine.data+i,"CHIM",4)){
  version_offset=i+4;break;
 }
 assert(version_offset && old_engine.data[version_offset]==2);
 old_engine.data[version_offset]=1;
 ChunkSource obsolete{old_engine.data,old_engine.size,0};
 assert(!parse_track_engn(obsolete,track_at(*details_restored,0,0),nullptr,nullptr));
 auto portable=std::make_unique<SoundState>(snapshot_sound(track_at(*preset,0,0)));
 assert(portable->chimera_phrase.size==sizeof ipa-1 &&
        !std::memcmp(portable->chimera_phrase.data,ipa,sizeof ipa-1));
 auto song=std::make_unique<ProjectState>();
 make_empty_project(*song);
 mount_sound(track_at(*song,0,5),*portable);
 assert(engine->stage_project(*song));render(*engine,24,visual);
 note(*engine,5,60,true);
 assert(render(*engine,4800,visual)>.001f);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);
 const char override_ipa[]="62\ti\n";
 assert(engine->stage_chimera_speech(5,override_ipa,sizeof override_ipa-1));
 note(*engine,5,60,true);
 assert(render(*engine,480,visual)==0);
 note(*engine,5,62,true);
 assert(render(*engine,4800,visual)>.001f);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);
 song->sounds[2]=*portable;
 song->clips[7]={0,true};
 auto step_track=track_at(*song,0,7);
 step_track.instrument=Instrument::PolySaw;
 step_track.steps[0].enabled=true;step_track.steps[0].sound=2;
 assert(engine->stage_project(*song));render(*engine,24,visual);
 assert(engine->submit({CommandType::Start,0,0,0}));
 assert(render(*engine,4800,visual)>.001f);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);
 assert(layer_leaf_supported(Instrument::Chimera));
 auto layered=track_at(*song,0,6);
 layered.instrument=Instrument::Layer;layered.layer.count=1;
 layered.layer.parts[0].sound=*portable;
 assert(engine->stage_project(*song));render(*engine,24,visual);
 note(*engine,6,60,true);
 assert(render(*engine,4800,visual)>.001f);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);

 const auto mode_target=engine_target(Instrument::Chimera,ChimeraProgram);
 const auto species_target=engine_target(Instrument::Chimera,ChimeraSpecies);
 assert(!valid_target_address(mode_target) && !valid_target_address(species_target));
 ParameterLock locks[kLocks]{};
 locks[0].enabled=true;locks[0].id=mode_target;locks[0].value=ChimeraBestiary;
 assert(resolve_target_value(*song,track_at(*song,0,5),5,mode_target,ChimeraSing,locks,0).value==ChimeraSing);
 auto portable_ui=std::make_unique<Performance>(*engine,*song);
 assert(portable_ui->select_track(5));portable_ui->set_mode(UiMode::Synth);
 assert(portable_ui->soft_key(3) && portable_ui->knob(6,1000));
 assert(track_at(*song,0,5).chimera.values[ChimeraProgram-kChimeraMacroCount]==ChimeraBestiary);

 // Consecutive steps must advance through a sustained score, including
 // the wrap back to the first step of the clip.
 make_empty_project(*song);
 song->clips[0]={0,true};
 auto sustained_track=track_at(*song,0,0);
 sustained_track.instrument=Instrument::Chimera;
 sustained_track.chimera.values[ChimeraProgram-kChimeraMacroCount]=ChimeraSing;
 const char sustained[]="60\tkaaaa\n";
 sustained_track.chimera_phrase.size=sizeof sustained-1;
 std::memcpy(sustained_track.chimera_phrase.data,sustained,sizeof sustained-1);
 sustained_track.length=2;
 sustained_track.steps[0].enabled=sustained_track.steps[1].enabled=true;
 assert(engine->stage_project(*song));render(*engine,24,visual);
 while(engine->pop_event(seek_event)){}
 assert(engine->submit({CommandType::Start,0,0,0}));
 unsigned onsets=0;
 for(unsigned i=0;i<12024;++i){
  engine->render(single,1);
  while(engine->pop_event(seek_event))if(seek_event.type==EngineEventType::Note && seek_event.track==0){
   const float expected=.060f+.125f*onsets++;
   assert(std::fabs(engine->chimera_sing_time()-expected)<.001f);
  }
 }
 assert(onsets==3);
 assert(engine->submit({CommandType::Stop,0,0,0}));render(*engine,24,visual);

 // A default PLAY audition uses the same bounded gate as other presets.
 portable->chimera.values[ChimeraProgram-kChimeraMacroCount]=ChimeraPlay;
 WavView preview_assets[kSampleAssets]{};
 assert(engine->preview_preset(8,*portable,preview_assets,song->assets,0,1));
 assert(render(*engine,2400,visual)>.001f);
 render(*engine,39600,visual);
 assert(render(*engine,2400,visual)==0);
 assert(engine->submit({CommandType::StopPreview,0,0,0}));render(*engine,24,visual);

 // Sweep the full physical control extremes with the firmware's allocator.
 // A port that tries to grow any workspace during rendering fails here.
 ChimeraVoice direct;
 ChimeraRestingShapes shapes;
 direct.init(shapes);assert(direct.ready());direct.trigger(0);
 for(unsigned shape=0;shape<32;++shape){
  float controls[5];for(unsigned p=0;p<5;++p)controls[p]=float((shape>>p)&1);
  for(unsigned i=0;i<2048;++i)assert(std::isfinite(direct.next(196,.9f,true,controls)));
 }
 float neutral[]={.5f,.5f,.5f,.5f,.65f};
 ChimeraState state;
 direct.stop();
 float previous_lip=100;
 for(unsigned body=0;body<3;++body){
  ChimeraGeometry idle{},active{};
  direct.geometry(idle,body,false);
  assert(idle.gate==0 && idle.outer[31].x<previous_lip);
  previous_lip=idle.outer[31].x;
  state.values[0]=float(body);
  state.values[ChimeraTipY-kChimeraMacroCount]=1;
  state.values[ChimeraVelum-kChimeraMacroCount]=1;
  direct.trigger(0);
  direct.update_model(state);
  float peak=0;
  for(unsigned frame=0;frame<7200;++frame)peak=std::fmax(peak,std::fabs(direct.next(220,1,true,neutral,&state)));
  assert(peak>.001f);
  direct.geometry(active);
  assert(active.gate>.3f && std::fabs(active.velum[16].y-idle.velum[16].y)>.01f);
  direct.stop();
 }
 state.values[ChimeraProgram-kChimeraMacroCount]=ChimeraBestiary;
 float trachea=0;
 for(unsigned species=0;species<4;++species){
  ChimeraGeometry idle{};
  direct.geometry(idle,species+3,false);
  assert(idle.model==species+3 && idle.animal[0].length>trachea);
  trachea=idle.animal[0].length;
  state.values[ChimeraSpecies-kChimeraMacroCount]=float(species);
  direct.trigger(60);direct.update_model(state);
  float peak=0;
  for(unsigned frame=0;frame<9600;++frame){
   float sample=direct.next(261.6256f,1,true,neutral,&state);
   assert(std::isfinite(sample));peak=std::fmax(peak,std::fabs(sample));
  }
  assert(peak>.001f);
  direct.stop();
 }
 // Restoring an already used body is sample-identical to its first attack.
 float reference[2048];
 for(unsigned repeat=0;repeat<2;++repeat){
  for(unsigned species:{0u,1u}){
   state.values[ChimeraSpecies-kChimeraMacroCount]=float(species);
   direct.trigger(60);direct.update_model(state);
   for(unsigned n=0;n<2048;++n){
    float x=direct.next(261.6256f,1,true,neutral,&state);
    if(species==0){if(repeat)assert(x==reference[n]);else reference[n]=x;}
   }
   direct.stop();
  }
 }
 std::puts("Chimera: shared voices, Mono/Legato, portable IPA, Layer, sustained Sing alignment, Beatbox and four species passed");
}
