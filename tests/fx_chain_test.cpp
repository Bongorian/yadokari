// Unit 17: F-01 insert bypass (ids 102/103 + TrackState.insert_disabled,
// TCOM optional tail) and the SCR-EDT-07 FX CHAIN page (fx_page 5).
#include "performance.h"
#include "talk_probe.h"
#include "project_codec.h"
#include <vector>
#include <memory>
#include <cmath>
#include <cassert>
#include <cstdio>
#include <cstring>
struct Sink { std::vector<uint8_t> bytes; bool write(const uint8_t* p,size_t n) { bytes.insert(bytes.end(),p,p+n); return true; } };
struct Source { const std::vector<uint8_t>& bytes; size_t pos=0; bool read(uint8_t* p,size_t n) { if(n>bytes.size()-pos) return false; for(size_t i=0;i<n;++i) p[i]=bytes[pos++]; return true; } bool at_end() const { return pos==bytes.size(); } };
using namespace groove;
// External carrier and modulator must work before any note opens the strip.
static void external_carrier(unsigned slot,unsigned type){
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 auto track=track_at(*project,0,3);
 track.instrument=Instrument::DaisyAnalogDrums;
 auto* fx=track.insert_fx+4*slot;
 fx[0]=float(type);fx[1]=0;fx[2]=2.f/3;fx[3]=1;
 auto engine=std::make_unique<Engine>();
 auto process=[&](){
  float input[48],output[48];
  double power=0;
  for(unsigned block=0;block<256;++block){
   for(unsigned i=0;i<24;++i){
    const unsigned n=block*24+i;
    input[2*i]=.3f*sinf(n*.063f);
    input[2*i+1]=.2f*(float(n%120)/60-1);
   }
   engine->render_ports(output,nullptr,input,24);
   for(float sample:output)power+=sample*sample;
  }
  return power;
 };
 assert(engine->stage_project(*project));
 assert(process()>.01);
 assert(engine->submit({CommandType::Panic,0,0,0}));
 assert(process()==0);
 assert(engine->submit({CommandType::SetInstrument,10,0,unsigned(Instrument::PolySaw)}));
 assert(process()==0);
 assert(engine->receive_midi({engine->samples_rendered(),0,1,{0xfb,0,0}},0));
 assert(process()>.01);
 assert(engine->submit({CommandType::Panic,0,0,0}));
 assert(process()==0);
 assert(engine->submit({CommandType::Start,0,0,0}));
 assert(process()>.01);
 // A live bypass fades the old effect, then silences the external input.
 Command enable{CommandType::SetParameter,3,0,0};
 enable.parameter=uint16_t(102+slot);
 enable.scalar=0;
 assert(engine->submit(enable));
 process();
 assert(process()==0);
 enable.scalar=1;
 assert(engine->submit(enable));
 assert(process()>.01);
 // Load into the same engine to catch old insert tails leaking across projects.
 track.insert_disabled=1u<<slot;
 assert(engine->stage_project(*project));
 assert(process()==0);
 track.insert_disabled=0;fx[2]=0;
 if(is_talk(type))fx[0]=float(talk_type(talk_model(type),false));
 assert(engine->stage_project(*project));
 assert(process()==0);
}

// Opposite control settings on the replacement must not change the outgoing tail.
static void switch_tail(){
 TrackInsertSlot a,b;
 a.init(48000);b.init(48000);
 for(unsigned i=0;i<550;++i){
  float l=.4f,r=-.4f,x=l,y=r;
  a.process(l,r,11,.2f,.75f,1);
  b.process(x,y,11,.2f,.75f,1);
 }
 for(unsigned i=0;i<120;++i){
  float l=.4f,r=-.4f,x=l,y=r;
  a.process(l,r,0,.2f,.75f,0);
  b.process(x,y,13,1,0,1);
  assert(l==x && r==y);
 }
}
// While dry, edits must still become the starting point of the next wet ramp.
static void bypassed_compressor(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 project->tracks[0].instrument=Instrument::PolySaw;
 auto engine=std::make_unique<Engine>(8000);
 assert(engine->stage_project(*project));
 auto ui=std::make_unique<Performance>(*engine,*project);
 float out[48];engine->render(out,0);
 assert(engine->submit({CommandType::Trigger,0,0,100}));
 auto frame=std::make_unique<AudioVisualFrame>();
 auto render=[&](){
  bool seen=false;
  for(unsigned i=0;i<20;++i){
   engine->render(out,24);
   while(engine->pop_visual(*frame))seen=true;
  }
  assert(seen);
 };
 render();
 for(float threshold:{.18f,.36f}){
  assert(ui->set_parameter(87,threshold));render();
  assert(frame->track_compressor[0][0]==threshold && frame->track_compressor[0][5]==0);
 }
 assert(ui->set_parameter(92,1));render();
 assert(frame->track_compressor[0][0]==.36f && frame->track_compressor[0][5]>0);
}

int main(){
 bypassed_compressor();
 switch_tail();
 external_carrier(0,kVocoderFx);external_carrier(1,kVocoderFx);
 {
  auto slot=std::make_unique<TrackInsertSlot>();
  std::vector<float> buffer(TrackInsertSlot::kModFloats,1.f);
  TalkProbeResult result{};
  assert(result.run(*slot,buffer.data()));
  auto bank=std::make_unique<ProjectState>();make_empty_project(*bank);
  auto copy=std::make_unique<ProjectState>();
  for(unsigned i=0;i<kTalkModels;++i){
   const unsigned type=talk_type(i,true);
   assert(fx_descriptor(type)->external_input && !fx_descriptor(talk_type(i,false))->external_input);
   assert(result.delay[i]>0);
   std::printf("TALK %u onset %u peak %.6f\n",i,result.delay[i],result.peak[i]);
   external_carrier(i%2,type);
   auto t=track_at(*bank,0,i);
   t.instrument=Instrument::DrumKit;
   t.insert_fx[0]=float(talk_type(i,false));t.insert_fx[4]=float(type);
   t.kit.pads[0].insert_fx[0]=float(type);
  }
  Sink encoded;assert(encode_project(encoded,*bank));
  Source source{encoded.bytes};assert(decode_project(source,*copy) && valid_project(*copy));
  for(unsigned i=0;i<kTalkModels;++i){
   auto t=track_at(*copy,0,i);
   assert(t.insert_fx[0]==talk_type(i,false) && t.insert_fx[4]==talk_type(i,true));
   assert(t.kit.pads[0].insert_fx[0]==talk_type(i,true));
  }
 }
 // ENABLE parameters are registered, default to enabled (1).
 assert(parameter_descriptor(102) && parameter_descriptor(103));
 assert(std::strcmp(parameter_descriptor(102)->name,"FX1 ENABLE")==0);
 auto original=std::make_unique<ProjectState>();auto& project=*original;
 make_empty_project(project);
 assert(parameter_base(project,track_at(project,0,0),102)==1.0f);
 assert(parameter_base(project,track_at(project,0,0),103)==1.0f);
 // The morph index sentinel keeps ENABLE ids out of the morph tables.
 assert(parameter_index(102)>=kMorphParameters && parameter_index(103)>=kMorphParameters);
 // set_track_parameter flips the persisted bits.
 auto trk=track_at(project,0,0);
 assert(set_track_parameter(trk,102,0.0f) && trk.insert_disabled==1);
 assert(set_track_parameter(trk,103,0.0f) && trk.insert_disabled==3);
 assert(set_track_parameter(trk,102,1.0f) && trk.insert_disabled==2);
 assert(valid_project(project));
 // Codec round trip preserves the mask; validation accepts it.
 Sink sink; assert(encode_project(sink,project));
 auto decoded=std::make_unique<ProjectState>();auto& back=*decoded;
 Source source{sink.bytes}; assert(decode_project(source,back));
 assert(track_at(back,0,0).insert_disabled==2);
 assert(valid_project(back));
 // CHAIN page navigation and actions through the real Performance surface.
 auto engine=std::make_unique<Engine>(48000);
 auto session=std::make_unique<ProjectState>();auto& live=*session;make_empty_project(live);
 auto controls=std::make_unique<Performance>(*engine,live);auto& perf=*controls;
 perf.set_mode(UiMode::Effects);
 assert(perf.fx_page()==0);
 for(int i=0;i<4;++i) perf.encoder_direction(0x08); // +1 page step each
 assert(perf.fx_page()==5); // page 4 (pad insert) skipped for non-kit tracks
 assert(perf.chain_node()==0);
 perf.encoder(1); assert(perf.chain_node()==1);
 assert(perf.knob_parameter(4)==97); // INSERT 1 MIX
 std::printf("fx-chain: page walk + node + key param ok\n");
 // BYPASS soft key toggles the persisted bit through the parameter path.
 assert(std::strcmp(perf.soft_label(5),"BYPASS")==0);
 assert(perf.soft_key(5));
 assert(track_at(live,live.active_pattern,0).insert_disabled==1);
 assert(parameter_base(live,track_at(live,0,0),102)==0.0f);
 assert(perf.soft_key(5));
 assert(track_at(live,live.active_pattern,0).insert_disabled==0);
 // EDIT soft key jumps to the SLOT page focused on the node slot.
 assert(perf.soft_key(6));
 assert(perf.fx_page()==3 && perf.fx_focus_slot()==0);
 std::printf("fx-chain test passed\n");
 return 0;
}
