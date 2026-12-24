#include "engine.h"
#include "dsp_probe_workload.h"
#include "update/serial_control.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <cstring>
static uint32_t clock_tick=0;static uint32_t clock_now(){return clock_tick+=3;}
static void reset_identity(){
 auto texture_a=std::make_unique<groove::TextureVoice>(),texture_b=std::make_unique<groove::TextureVoice>();
 auto resonator_a=std::make_unique<groove::ResonatorVoice>(),resonator_b=std::make_unique<groove::ResonatorVoice>();
 float texture[15]={0,.5f,.8f,0,.8f,.4f,1,.7f,.5f,.6f,0,0,52,0,1};
 float resonator[8]={1,2,.8f,.7f,.6f,.5f,0,36};
 texture_a->init(123);texture_b->init(123);resonator_a->init(123);resonator_b->init(123);
 texture_a->trigger();texture_b->trigger();assert(resonator_a->trigger(60) && resonator_b->trigger(60));
 float a,b,c,d;for(unsigned i=0;i<256;++i){texture_a->next(texture,.2f,-.1f,a,b);texture_b->next(texture,.2f,-.1f,c,d);resonator_a->next(resonator,0,a,b);resonator_b->next(resonator,0,c,d);}
 texture_a->init(456);texture_b->reset(456);resonator_a->init(456);resonator_b->reset(456);
 assert(!texture_b->frozen() && texture_b->boundary() && resonator_b->boundary());
 resonator_b->next(resonator,0,a,b);assert(a==0 && b==0);
 texture_a->trigger();texture_b->trigger();assert(resonator_a->trigger(63) && resonator_b->trigger(63));
 for(unsigned i=0;i<4096;++i){texture_a->next(texture,.2f,-.1f,a,b);texture_b->next(texture,.2f,-.1f,c,d);assert(a==c && b==d);resonator_a->next(resonator,0,a,b);resonator_b->next(resonator,0,c,d);assert(a==c && b==d);}
}
static void downsample_last_input(){
 using namespace groove;
 TextureRateConverter<2,3> ring;
 ring.reset();
 for(unsigned block=0;block<64;++block){
  TextureStereo input[24],early[16],late[16],worker[16];
  for(unsigned i=0;i<24;++i)input[i]={float((block*41+i*17)%101)/99.f,float((block*3+i*7)%53)/55.f};
  const auto* first=ring.append(input,23);
  TextureFirWork job;job.capture_down<23>(first);job.render_to(worker);
  TextureFirWork::Down::render(first,24,early);
  ring.append(input+23,1);
  TextureFirWork::Down::render(first,24,late);
  assert(!std::memcmp(early,late,sizeof late) && !std::memcmp(worker,late,sizeof late));
 }
}
static void short_input_prefers_idle_lane(){
 using namespace groove;
 auto slot=std::make_unique<RenderBundleSlot>(true);
 slot->set_render(render_bundle_job);
 slot->worker_ready(0);slot->worker_ready(1);
 auto* occupied=slot->claim();
 auto* reserved=slot->claim();
 assert(occupied && reserved);
 occupied->frames=0;
 slot->publish(*occupied);
 TextureStereo window[TextureFirWork::Down::kHistory+24]{};
 auto* samples=window+TextureFirWork::Down::kHistory;
 for(unsigned i=0;i<24;++i)samples[i]={float(i)/24.f,-float(i)/24.f};
 TextureFirJob input;
 assert(input.submit_input<23>(slot.get(),samples,0));
 assert(slot->index(*input.job)==2);
 // Slot 2 and slot 0 ordinarily share lane 0. Lane 1 can finish
 // the conversion before retiring the first publication.
 assert(slot->process_one(1));
 assert(slot->progress(*input.job)==1 && !slot->progress(*occupied));
 TextureStereo scratch[16]{};
 TextureFrame expected[16],result[16];
 TextureFirWork::Down::render(samples,24,scratch);
 encode_texture_pcm(scratch,expected);
 assert(input.take_input(scratch,result));
 assert(!std::memcmp(result,expected,sizeof result));
 slot->retire(*occupied);slot->retire(*reserved);
 assert(!slot->process_one(0) && !slot->process_one(1));
}
static void spread_texture_deadlines(){
 using namespace groove;
 auto slot=std::make_unique<RenderBundleSlot>();
 slot->worker_ready();
 slot->set_render(render_bundle_job);
 auto voices=std::make_unique<TextureVoice[]>(16);
 for(unsigned track=0;track<16;++track){
  voices[track].assign_track(track);
  voices[track].init(100+track);
 }
 float params[15]={0,.4f,.7f,0,.7f,.5f,.6f,.3f,.2f,.1f,0,0,1,0,1};
 for(unsigned n=0;n<23;++n){
  const auto before=slot->counts().submitted;
  for(unsigned track=0;track<16;++track){
   float l,r;
   voices[track].next(params,0,0,l,r,slot.get(),n);
   assert(l==0 && r==0);
  }
  assert(slot->counts().submitted-before==unsigned(n>=1 && n<=16));
 }
 for(unsigned track=0;track<16;++track){
  const auto& job=slot->at(track);
  assert(job.fir.direction==TextureFirWork::Direction::Upsample && job.start_sample==24);
  voices[track].reset(100+track);
 }
 assert(!slot->process_one());
}
static void shared_texture_inputs(){
 using namespace groove;
 auto pool=std::make_unique<TextureInputs>();
 auto slot=std::make_unique<RenderBundleSlot>();
 slot->set_render(render_bundle_job);
 slot->worker_ready();
 auto reference=std::make_unique<TextureVoice[]>(3);
 auto actual=std::make_unique<TextureVoice[]>(3);
 float params[15]={0,.4f,.7f,0,.7f,.5f,.6f,.3f,.2f,.1f,0,0,1,0,1};
 for(unsigned t=0;t<3;++t){
  reference[t].init(t+1);
  actual[t].assign_track(t);
  actual[t].init(t+1);
 }
 bool audible=false;
 for(unsigned n=0;n<24000;++n){
  // Reset the original publisher with both a queued and a ready job,
  // then reset all readers and restart on the same sample.
  if(n==120 || n==167 || n==480 || n==960){
   for(unsigned t=0;t<(n>=480?3u:1u);++t){
    reference[t].reset(t+1);
    actual[t].reset(t+1);
   }
  }
  auto before=slot->counts().submitted;
  for(unsigned t=0;t<3;++t){
   float x=float(int(n*73%331)-165)/200.f;
   // Aliasing source IDs. Only the final stereo pair of the early
   // window differs, then that difference moves into the FIR history.
   float y=t==2 && n%384==46?.875f:-x;
   float l,r,a,b;
   reference[t].next(params,x,y,l,r);
   actual[t].next(params,x,y,a,b,n<12000?slot.get():nullptr,n,pool.get(),t==2?17:1);
   assert(a==l && b==r);
   audible|=l!=0 || r!=0;
  }
  if(n==23)assert(slot->counts().submitted-before==1);
  if(n==46 || n==71)assert(slot->counts().submitted-before==2);
  if(n%96<48)while(slot->process_one()){}
 }
 assert(audible);
 for(unsigned t=0;t<3;++t)actual[t].reset(0);
 while(slot->process_one()){}
}
static void fir_deadlines(){
 groove::TextureVoice reference,assisted;
 auto slot=std::make_unique<groove::RenderBundleSlot>(true);
 slot->set_render(groove::render_bundle_job);slot->worker_ready(0);slot->worker_ready(1);
 float params[15]={0,.4f,.7f,0,.7f,.5f,.6f,.3f,.2f,.1f,0,0,1,0,1};
 reference.init(42);assisted.assign_track(0);assisted.init(42);
 for(unsigned n=0;n<96000;++n){
  // Discard a completed early job, then a queued one, before the last input.
  if(n==47 || n==94 || n==12345){reference.reset(17);assisted.reset(17);}
  params[0]=float((n/24000)%4);
  float input=float(int((n*173u)%1000)-500)/500.f;
  float l,r,a,b;reference.next(params,input,-input,l,r);
  assisted.next(params,input,-input,a,b,slot.get(),n);
  assert(l==a && r==b);
  if(n%96<48){slot->process_one(0);slot->process_one(1);}
 }
 auto counts=slot->counts();assert(counts.up_adopted && counts.up_late);
 assert(counts.second_down_adopted && counts.second_down_late);
 assert(counts.fir_adopted>counts.up_adopted+counts.second_down_adopted);
 assert(counts.fir_late>counts.up_late+counts.second_down_late);
}
// Independent 48-frame schedule. It materializes both output halves at once
// and therefore detects a displaced sample even when both worker paths agree.
static void texture_output_timing(){
 using namespace groove;
 TextureDsp whole;
 TextureVoice live;live.assign_track(15);
 auto slot=std::make_unique<RenderBundleSlot>();
 slot->set_render(render_bundle_job);slot->worker_ready();
 unsigned quiet_submissions=0;
 bool resumed=false;
 TextureRateConverter<2,3> down;
 TextureRateConverter<3,2> up;
 TextureStereo input[48]{},output[48]{},native[32]{};
 TextureFrame encoded[32],processed[32];
 float params[15]={0,.4f,.7f,0,.7f,.5f,.6f,.3f,.2f,.1f,0,0,1,0,1};
 unsigned pos=0;
 bool strum=false;
 auto reset=[&](unsigned seed){
  whole.init(seed);live.reset(seed);down.reset();up.reset();
  for(auto& frame:output)frame={};
  pos=0;strum=false;
 };
 reset(42);
 float peak=0;
 for(unsigned n=0;n<128000;++n){
  if(n==48 || n==7199 || n==10249)reset(n+17);
  if(n%8119==0){live.reseed(n+77);whole.reseed(n+77);}
  if(n%997==0){strum=true;live.trigger();}
  params[0]=float(n/32000);
  params[11]=float(n/8000%4);
  input[pos]={float(int((n*173)%1000)-500)/500.f,float(int((n*79)%970)-485)/485.f};
  float l,r;
  // A dry impulse must keep its complete FIR tail. After a long gap the
  // next attack must match the full converter, including its first frame.
  params[6]=n<6000?0.f:.6f;
  if(n>=1200 && n<4800)input[pos]=n==1200?TextureStereo{0,-.8f}:TextureStereo{};
  if(n==4800)input[pos]={.65f,0};
  const auto before=slot->counts().submitted;
  live.next(params,input[pos].l,input[pos].r,l,r,n<6000?slot.get():nullptr,n);
  if(n>=3600 && n<4560)quiet_submissions+=unsigned(slot->counts().submitted-before);
  if(n>4800 && n<6000 && (l!=0 || r!=0))resumed=true;
  if(n%96<48)while(slot->process_one()){}
  assert(l==output[pos].l && r==output[pos].r);
  peak=std::fmax(peak,std::fabs(l));
  if(++pos!=48)continue;
  pos=0;
  down.block(input,48,native);
  encode_texture_pcm(native,encoded);encode_texture_pcm(native+16,encoded+16);
  whole.process(params,encoded,processed,strum,false);
  strum=false;
  decode_texture_pcm(processed,native);decode_texture_pcm(processed+16,native+16);
  up.block(native,32,output);
 }
 // Twenty quiet blocks publish only the two input halves per block.
 assert(quiet_submissions==40 && resumed && peak>.01f);
}
static void independent_tracts(){
 groove::TalkGroup group;groove::TalkTract voices[4];unsigned rng=17;
 for(unsigned n=0;n<48000;++n){
  for(unsigned lane=0;lane<4;++lane){
   rng=rng*1664525u+1013904223u;
   if((n/73+lane)%7==0)continue;
   if(n%677==lane){group.reset(lane);voices[lane].reset();}
   float x=float((n/77+lane)%101)/101,y=float((n/17+lane)%79)/79;
   float input=float(int(rng>>16)-32768)/32768;
   assert(group.collect(lane,input,x,y)==voices[lane].process(input,x,y));
  }
  group.flush();
 }
}
static void idle_strip_and_insert(){
 using namespace groove;
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 auto track=track_at(*project,0,3);
 track.instrument=Instrument::DaisyAnalogDrums;
 track.level=.1f;
 track.insert_fx[0]=11;
 track.insert_fx[3]=.75f;
 auto plain=std::make_unique<Engine>(),profiled=std::make_unique<Engine>();
 float x[48],y[48];
 for(auto* engine:{plain.get(),profiled.get()}){
  assert(engine->stage_project(*project));
  engine->render(x,0);
 }
 // Only one empty strip is muted. Its gain must keep moving before
 // the first note, even though there is no audio to route yet.
 assert(profiled->submit({CommandType::SetMute,3,0,1}));
 for(unsigned i=0;i<64;++i){plain->render(x,24);profiled->render(y,24);}
 assert(profiled->submit({CommandType::SetMute,3,0,0}));
 Command hit{CommandType::Trigger,3,0,100};
 assert(plain->submit(hit) && profiled->submit(hit));
 plain->render(x,24);profiled->render(y,24);
 float full=0,faded=0;
 for(unsigned i=0;i<48;++i){full+=fabsf(x[i]);faded+=fabsf(y[i]);}
 assert(full>0 && faded>0 && faded<.25f*full);

 // Exercise the same insert with and without detailed timing. The
 // sampled clock only runs every 127 blocks, detail timing runs throughout.
 plain=std::make_unique<Engine>();
 profiled=std::make_unique<Engine>();
 for(auto* engine:{plain.get(),profiled.get()}){
  assert(engine->stage_project(*project));
  engine->render(x,0);
  assert(engine->submit(hit));
 }
 auto& profile=profiled->dsp_profile();
 assert(profile.begin(clock_now,0,true));
 profile.begin_measurement();
 for(unsigned i=0;i<256;++i){
  plain->render(x,24);profiled->render(y,24);
  assert(!std::memcmp(x,y,sizeof x));
 }
 profile.stop();profiled->render(y,0);
 assert(profile.ready() && profile.counter(DspProfile::fx(0,11)).calls);
 assert(profile.snapshot().peak.inserts[0]);
 const unsigned filter=DspProfile::system_base+DspProfile::Filter;
 const unsigned drive=DspProfile::system_base+DspProfile::Drive;
 assert(!profile.counter(filter).calls && !profile.counter(drive).calls);
 track.cutoff=.4f;track.drive=.6f;
 for(auto* engine:{plain.get(),profiled.get()}){
  assert(engine->stage_project(*project));
  engine->render(x,0);
  assert(engine->submit(hit));
 }
 assert(profile.begin(clock_now));
 profile.begin_measurement();
 for(unsigned i=0;i<256;++i){
  plain->render(x,24);profiled->render(y,24);
  assert(!std::memcmp(x,y,sizeof x));
 }
 profile.stop();profiled->render(y,0);
 assert(profile.ready() && profile.counter(filter).calls && profile.counter(drive).calls);
}
static void staggered_texture(){
 using namespace groove;
 TextureVoice regular,offset;
 float params[15]={0,.4f,.7f,0,.7f,.5f,0,.3f,.2f,.1f,0,1,1,0,1};
 for(unsigned pass=0;pass<8;++pass){
  assert(regular.stage_layout(0,1) && offset.stage_layout(0,1));
  regular.accept_layout(71);offset.accept_layout(71,pass);
  const unsigned prefix=24*(pass%2)+12*((pass/2)%2);
  float peak=0;
  for(unsigned i=0;i<1201;++i){
   // Count actual block starts, including the first admission.
   assert(regular.boundary()==(i%48==0));
   assert(offset.boundary()==(i==0 || (i+prefix)%48==0));
   float x=i%97==0?.7f:0,l,r,u,v;
   regular.next(params,x,-x,l,r);offset.next(params,x,-x,u,v);
   assert(l==u && r==v);
   if(l>peak)peak=l;
  }
  assert(peak>.1f);
 }
}
static void sampling_windows(){
 auto p=std::make_unique<groove::DspProfile>();
 assert(p->begin(clock_now));
 p->begin_measurement();
 for(unsigned i=0;i<256;++i){
  p->block_begin();
  const bool sampled=p->clock()!=nullptr;
  p->block_end(24);
  assert(p->last_block().sampled==sampled);
  assert(sampled==(i%127==0));
 }
 p->stop();p->block_begin();p->block_end(24);
 assert(!p->last_block().sampled);
}
int main(){
 short_input_prefers_idle_lane();
 sampling_windows();
 staggered_texture();
 idle_strip_and_insert();
 independent_tracts();downsample_last_input();spread_texture_deadlines();shared_texture_inputs();fir_deadlines();texture_output_timing();
 reset_identity();
 groove::update::SerialControl serial;groove::update::SerialCommand command=groove::update::SerialCommand::None;for(char c: "!GBX1 DSPTEST\n")if(c)command=serial.feed(uint8_t(c));assert(command==groove::update::SerialCommand::DspTest);for(char c: "!GBX1 DSPSTRESS\n")if(c)command=serial.feed(uint8_t(c));assert(command==groove::update::SerialCommand::DspStress);
 for(char c:"!GBX1 DSPWT\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspWavetable);
 for(char c:"!GBX1 DSPTHERMAL\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspThermal);
 for(char c:"!GBX1 DSPPEAK\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspPeak);
 for(char c:"!GBX1 DSPCHIMERA\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspChimera && unsigned(command)==45);
 for(char c:"!GBX1 DSPTALK\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspTalk && unsigned(command)==46);
 for(char c:"!GBX1 DSPBLEND\n")if(c)command=serial.feed(uint8_t(c));
 assert(command==groove::update::SerialCommand::DspBlend && unsigned(command)==47);
 auto profiler=std::make_unique<groove::DspProfile>();assert(profiler->quiescent());assert(!profiler->begin(nullptr));assert(profiler->begin(clock_now,4));assert(!profiler->begin(clock_now));profiler->block_begin();profiler->control_end(4,true);{groove::DspTimingScope timer(*profiler,groove::DspProfile::voice(2,0));}profiler->cut(groove::DspProfile::Control,24);profiler->block_end(24);profiler->stop();assert(!profiler->ready());profiler->block_begin();assert(profiler->ready());assert(profiler->snapshot().sampled==1 && profiler->snapshot().control_calls==1);assert(profiler->counter(64).frames==1 && profiler->counter(64).ticks==3 && profiler->counter(64).max_voice_q16==3*65536);
 assert(profiler->begin(clock_now,5));profiler->block_begin();profiler->control_end(4,false);{groove::DspTimingScope timer(*profiler,64);}profiler->block_end(24);profiler->stop();profiler->block_begin();assert(profiler->ready() && !profiler->counter(64).calls && profiler->snapshot().control_calls==1);
 auto project=std::make_unique<groove::ProjectState>();
 bool ch_models[7]{};
 bool wt_cases[2][groove::kDspWavetableVariants]{};
 bool talk_instances[33]{},choir[2][4]{};
 for(unsigned i=0;i<groove::dsp_case_count();++i){
  const auto c=groove::dsp_condition(i);
  groove::make_dsp_probe_project(*project,c);
  assert(groove::valid_project(*project) && project->random_seed==0x57313001);
  if(c.kind==groove::DspCondition::Insert)assert(project->tracks[0].plaits_model==0);
  for(auto& sound:project->sounds)assert(sound.instrument==groove::Instrument::Empty);
  if(c.kind==groove::DspCondition::Leaf && c.engine==groove::Instrument::Chimera){
   assert(c.variant<7 && groove::chimera_model(project->tracks[0].chimera)==c.variant);
   ch_models[c.variant]=true;
  }
  if(c.kind==groove::DspCondition::Insert && c.variant==groove::kTalkFx){
   unsigned count=0;
   for(auto& track:project->tracks)for(unsigned slot:{0u,4u})
    if(track.insert_fx[slot]==groove::kTalkFx && track.insert_fx[slot+3]>0)++count;
   assert(count==c.tracks+c.second_inserts && count<=32);
   talk_instances[count]=true;
  }
  if(c.kind==groove::DspCondition::Wavetable){
   assert(c.tracks==1 && (c.notes==1 || c.notes==4) && c.variant<groove::kDspWavetableVariants);
   const auto& v=project->tracks[0].wavetable.values;
   assert((v[groove::WavetableWarpAmount]!=0)==(c.variant>=3));
   assert((v[groove::WavetablePmAmount]!=0)==(c.variant==2 || (c.variant>=3 && ((c.variant-3)&2))));
   wt_cases[c.notes==4][c.variant]=true;
  }
  if(c.kind==groove::DspCondition::Choir){
   assert(c.variant>=1 && c.variant<=4 && (c.notes==1 || c.notes==4));
   assert(groove::chimera_unison(project->tracks[0].chimera)==c.variant);
   choir[c.notes==4][c.variant-1]=true;
  }
 }
 for(bool covered:ch_models)assert(covered);
 for(unsigned count=1;count<=32;++count)assert(talk_instances[count]);
 for(auto& notes:wt_cases)for(bool present:notes)assert(present);
 for(auto& notes:choir)for(bool present:notes)assert(present);
 auto a=std::make_unique<groove::Engine>(),b=std::make_unique<groove::Engine>();groove::make_dsp_probe_project(*project,{groove::DspCondition::Leaf,groove::Instrument::Additive,0,1,1});assert(a->stage_project(*project) && b->stage_project(*project));float x[48],y[48];a->render(x,24);b->render(y,24);assert(b->dsp_profile().begin(clock_now,0,true));b->dsp_profile().begin_measurement();groove::Command c{groove::CommandType::Trigger,0,0,100};c.parameter=1;c.scalar=60;assert(a->submit(c) && b->submit(c));for(unsigned n=0;n<300;++n){a->render(x,24);b->render(y,24);assert(!std::memcmp(x,y,sizeof x));}assert(b->dsp_profile().last_block().ticks>0);b->dsp_profile().stop();b->render(y,24);assert(!b->dsp_profile().last_block().ticks);assert(b->dsp_profile().ready());
 const auto& peak=b->dsp_profile().snapshot().peak;assert(peak.tracks[0] && peak.stages[groove::DspProfile::Tracks]);
 groove::make_empty_project(*project);auto& track=project->tracks[0];track.instrument=groove::Instrument::Layer;track.layer.count=2;track.layer.parts[0].sound.instrument=groove::Instrument::Additive;track.layer.parts[1].sound.instrument=groove::Instrument::Resonator;assert(groove::layer_status(track.layer)==groove::LayerReason::Unsupported);assert(a->stage_project(*project));a->render(x,24);assert(a->submit(c));a->render(x,24);assert(!a->poly_note_count(0) && a->layer_last_reason(0)==groove::LayerReason::Unsupported);
 assert(a->submit({groove::CommandType::Panic,0,0,0}));a->render(x,24);assert(a->layer_last_reason(0)==groove::LayerReason::Ready);assert(a->submit(c));a->render(x,24);assert(a->layer_last_reason(0)==groove::LayerReason::Unsupported);
 groove::make_empty_project(*project);assert(a->stage_project(*project));a->render(x,24);assert(a->layer_last_reason(0)==groove::LayerReason::Ready);
 std::printf("DSP profile handoff, generation isolation, PCM identity, %u fixed conditions and atomic track-backed Layer rejection passed\n",groove::dsp_case_count());
}
