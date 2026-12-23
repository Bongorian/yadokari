#include "engine.h"
#include "native_stress_project.h"
#include "performance.h"
#include "project_codec.h"
#include <cassert>
#include <cmath>
#include <memory>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace groove;
// Record the selected internal bus and the TEXTURE dry tap independently.
// The dry processor must see exactly the previous frame, in either track order.
static void check_internal_bus_frames(){
 auto p=std::make_unique<ProjectState>();
 auto bus=std::make_unique<Engine>(),dry=std::make_unique<Engine>();
 TextureVoice reference;
 for(unsigned texture:{0u,15u})for(unsigned tap:{0u,1u,2u,3u,4u}){
  make_empty_project(*p);const unsigned tone=15-texture;
  const unsigned sources[]={3+tone,19+tone,35+tone,53,0};
  const unsigned source=sources[tap];
  p->random_seed=31415;p->tracks[tone].instrument=Instrument::Additive;
  p->routing.groups[0].members=uint16_t(1u<<tone);
  auto& t=p->tracks[texture];t.instrument=Instrument::Texture;
  t.texture.values[12]=float(source);t.texture.values[6]=0;
  for(Engine* engine:{bus.get(),dry.get()}){
   assert(engine->stage_project(*p));float zero[2]{};engine->render(zero,0);
   Command c{CommandType::Trigger,uint8_t(tone),0,110};c.parameter=1;c.scalar=61;
   assert(engine->submit(c));
  }
  constexpr unsigned frames=3072;
  assert(bus->start_live_record(false,frames,uint8_t(source)));
  assert(dry->start_live_record(false,frames,uint8_t(19+texture)));
  reference.init(p->random_seed^(texture*0x9e3779b9u));LiveRecordFrame previous{};
  float peak=0,pcm[50];
  for(unsigned done=0;done<frames;){
   unsigned n=done%2?23:25;if(n>frames-done)n=frames-done;
   bus->render(pcm,n);dry->render(pcm,n);
   for(unsigned i=0;i<n;++i){
    float l,r;reference.next(t.texture.values,previous.l,previous.r,l,r);
    LiveRecordFrame actual;assert(bus->pop_live_record(previous) && dry->pop_live_record(actual));
    assert(l==actual.l && r==actual.r);peak=fmaxf(peak,fabsf(l));
   }
   done+=n;
  }
  assert(peak>.00001f && bus->live_record_done() && dry->live_record_done());
  bus->finish_live_record();dry->finish_live_record();
 }
}
// Exercise every scheduling offset with a non-silent input. In particular,
// sample 24 publishes the first downsampling window even without a helper.
static void check_cached_frames(){
 auto reference=std::make_unique<TextureVoice>();
 auto cached=std::make_unique<TextureVoice>();
 TextureState patch;
 patch.values[6]=0;
 for(unsigned track=0;track<16;++track){
  for(auto* v:{reference.get(),cached.get()}){
   v->assign_track(track);
   assert(v->stage_layout(0,0));
   v->accept_layout(777,track);
  }
  unsigned copies=0;
  float peak=0;
  for(unsigned frame=0;frame<1024;++frame){
   TextureStereo input{float(int(frame%61)-30)*.02f,float(int(frame%73)-36)*.01f};
   if(frame==97 || frame==432){reference->trigger();cached->trigger();}
   float al,ar,bl,br;
   reference->next(patch.values,input.l,input.r,al,ar);
   if(cached->exchange_cached(input,bl,br))++copies;
   else cached->next(patch.values,input.l,input.r,bl,br);
   assert(al==bl && ar==br);
   assert(reference->boundary()==cached->boundary());
   peak=fmaxf(peak,fabsf(al));
  }
  assert(copies>800 && peak>.01f);
 }
}

// A route-free active macro forces the full resolver without changing
// the sound. Exercise repeated triggers and returning from an input lock.
static void compare_recorded_steps(){
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 project->tempo=300;
 auto track=track_at(*project,0,0);
 track.instrument=Instrument::Texture;
 track.length=4;
 track.texture.values[6]=.4f;
 for(unsigned i=0;i<4;++i){
  auto& step=track.steps[i];
  step.enabled=true;step.note=uint8_t(60+i);step.velocity=92;step.gate=48;step.probability=100;
  step.chord[0]=67;
 }
 auto& lock=track.steps[2].locks[0];
 lock.id=632;lock.value=0;lock.enabled=true;
 for(auto& route:project->macros[0].routes)route.enabled=false;
 auto render=[&](bool general){
  project->macros[0].active=general;
  auto engine=std::make_unique<Engine>(48000);
  assert(engine->stage_project(*project));
  float pcm[48],input[48];
  engine->render(pcm,0);
  assert(engine->start_live_record(false,14400,19));
  assert(engine->submit({CommandType::Start,0,0,0}));
  std::vector<float> audio;
  std::vector<uint64_t> notes;
  float peak=0;
  for(unsigned frame=0;frame<14400;frame+=24){
   for(unsigned i=0;i<48;++i)input[i]=float(int((2*frame+i)%71)-35)*.01f;
   engine->render_ports(pcm,nullptr,input,24);
   LiveRecordFrame f;
   while(engine->pop_live_record(f)){
    audio.push_back(f.l);audio.push_back(f.r);peak=fmaxf(peak,fabsf(f.l));
   }
   EngineEvent ev;
   while(engine->pop_event(ev))if(ev.type==EngineEventType::Note)notes.push_back((ev.sample<<8)|ev.value);
  }
  assert(peak>.01f && audio.size()==28800 && notes.size()==6);
  assert(engine->live_record_done() && !engine->live_record_failed());
  return std::make_pair(audio,notes);
 };
 const auto planned=render(false);
 const auto general=render(true);
 assert(planned.second==general.second);
 assert(!std::memcmp(planned.first.data(),general.first.data(),planned.first.size()*sizeof(float)));
}

// At 300 BPM the stress pattern fires every fourth step (9,600 samples).
// Silent steps and sparse phrases must leave the display clock alone.
static void check_attack_window(){
 for(unsigned requests:{3u,4u,12u}){
  auto p=std::make_unique<ProjectState>();
  make_native_stress_project(*p,5);
  for(unsigned t=requests;t<16;++t)track_at(*p,0,t).steps[4].enabled=false;
  auto engine=std::make_unique<Engine>(48000);
  assert(engine->stage_project(*p));
  float pcm[48]{};
  engine->render(pcm,0);
  assert(engine->submit({CommandType::Start,0,0,0}));
  for(unsigned frame=0;frame<=9600;frame+=24){
   engine->render(pcm,24);
   assert(engine->texture_attack_pending()==(requests>=4 && frame>=9600-6*24 && frame<9600));
  }
 }
}

int main(int argc,char** argv){
 check_attack_window();
 compare_recorded_steps();
 check_cached_frames();
 bool state_only=argc==2 && !std::strcmp(argv[1],"--state-only");assert(argc==1 || state_only);
 auto project=std::make_unique<ProjectState>();auto engine=std::make_unique<Engine>(48000);
 auto reference=std::make_unique<TextureVoice>();float main[96]{},input[96]{};double maximum=0;float peak=0;
 make_empty_project(*project);track_at(*project,0,0).instrument=Instrument::Texture;
 if(!state_only)check_internal_bus_frames();
 if(!state_only)for(unsigned mode=0;mode<4;++mode)for(unsigned quality=0;quality<4;++quality){
  make_empty_project(*project);project->random_seed=0x12345678;
  auto track=track_at(*project,0,0);track.instrument=Instrument::Texture;
  float case_peak=0;track.texture.values[4]=.8f;track.texture.values[0]=float(mode);track.texture.values[11]=float(quality);track.texture.values[6]=1; // Include the exact crossfade-table endpoint.
  assert(engine->stage_project(*project));engine->render(main,0);reference->init(project->random_seed);
  assert(engine->start_live_record(false,192000,19));
  for(unsigned frame=0;frame<192000;frame+=48){
   for(unsigned i=0;i<48;++i){input[2*i]=.4f*sinf(float(frame+i)*.075f);input[2*i+1]=.3f*sinf(float(frame+i)*.039f);}
   engine->render_ports(main,nullptr,input,48);
   for(unsigned i=0;i<48;++i){float l,r;reference->next(track.texture.values,input[2*i],input[2*i+1],l,r);LiveRecordFrame received;assert(engine->pop_live_record(received));
    maximum=fmax(maximum,fmax(fabs(double(received.l)-l),fabs(double(received.r)-r)));peak=fmaxf(peak,fabsf(l));case_peak=fmaxf(case_peak,fmaxf(fabsf(l),fabsf(r)));
   }
  }
  std::fprintf(stderr,"Texture mode %u quality %u peak %.6f\n",mode,quality,case_peak);assert(case_peak>0);assert(engine->live_record_done() && !engine->live_record_failed());engine->finish_live_record();
 }
 if(!state_only){std::printf("Texture Engine line-in to dry capture: 16 cases max error %.9g peak %.6f\n",maximum,peak);assert(maximum==0 && peak>0);std::fflush(stdout);}
 for(unsigned id=620;id<635;++id){auto t=track_at(*project,0,0);const auto* d=parameter_descriptor(id);assert(set_track_parameter(t,id,d->maximum));assert(track_parameter(t,id)==d->maximum);assert(parameter_at(parameter_index(id))==id);}
 snapshot_sound(project->sounds[3],track_at(*project,0,0)); // INPUT stays on Track, outside the preset.
 assert(project->sounds[3].texture.values[12]==1 && track_at(*project,0,0).texture.values[12]==60);
 ChunkBuffer encoded;assert(encode_project_buffer(encoded,*project));ChunkSource view{encoded.data,encoded.size,0};auto restored=std::make_unique<ProjectState>();assert(decode_project(view,*restored));
 for(unsigned i=0;i<15;++i){assert(track_at(*restored,0,0).texture.values[i]==track_at(*project,0,0).texture.values[i]);assert(restored->sounds[3].texture.values[i]==project->sounds[3].texture.values[i]);}
 Performance perf(*engine,*project);perf.set_mode(UiMode::Synth);assert(perf.set_instrument(Instrument::Texture));assert(perf.core_parameter(0)==engine_target(Instrument::Texture,0));
 assert(perf.set_parameter(engine_target(Instrument::Texture,0),1));perf.set_shift(true);assert(perf.knob_parameter(0)==engine_target(Instrument::Texture,0));assert(perf.knob(0,1000));assert(perf.knob_value(0)==2);perf.set_shift(false);
 assert(perf.soft_key(2));assert(perf.core_parameter(0)==engine_target(Instrument::Texture,6) && perf.knob_parameter(6)==0);
 assert(perf.soft_key(3));assert(perf.core_parameter(0)==632 && perf.core_parameter(4)==engine_target(Instrument::Texture,13));assert(!perf.knob(7,1000));
 assert(perf.soft_key(5));assert(perf.mode()==UiMode::Modulation);
 // High-cost input processors are refused explicitly, without altering saved
 // quality, mode or track count. The same DSP owner publishes the masks.
 make_native_stress_project(*project,15);assert(engine->stage_project(*project));float budget_audio[96]{};engine->render(budget_audio,48);assert(engine->native_active_mask()==1 && engine->native_refused_mask()==65534);for(const auto& t:project->tracks)assert(t.texture.values[0]==3 && t.texture.values[11]==0);
 // A live instrument change must retire the old parameter bank and its ticket.
 for(unsigned t=2;t<16;++t)track_at(*project,0,t).instrument=Instrument::Empty;
 track_at(*project,0,0).texture.values[11]=1; // Spectral reserves 600 burst units.
 auto second=track_at(*project,0,1);
 second.instrument=Instrument::Resonator;
 assert(engine->stage_project(*project));
 engine->render(budget_audio,48);
 assert(engine->submit({CommandType::Trigger,1,0,110}));
 engine->render(budget_audio,48);
 assert(engine->native_active_mask()==3);
 // The 1133-unit Texture cannot replace the former Resonator alongside track 0.
 assert(engine->submit({CommandType::SetInstrument,1,0,uint16_t(Instrument::Texture)}));
 engine->render(budget_audio,48);
 assert(engine->native_active_mask()==1 && engine->native_refused_mask()==2);
 assert(engine->submit({CommandType::SetInstrument,1,0,uint16_t(Instrument::Empty)}));
 engine->render(budget_audio,48);
 assert(engine->native_active_mask()==1 && engine->native_refused_mask()==0);
 std::puts("Texture Track/preset INPUT separation, codec and scoped controls passed");
}
