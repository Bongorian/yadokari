#include "engine.h"
#include "live_arp.h"
#include <algorithm>
#include <vector>
#include <memory>
#include <cassert>
#include <cstdio>
using namespace groove;
static void reload_controllers(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 auto track=track_at(*project,0,0);
 track.instrument=Instrument::ExternalMidi;track.midi_channel=0;track.midi_program=2;
 track.expression_used=3;track.pitch_bend=9728;track.pressure=91;
 track.nrpn[0].enabled=true;track.nrpn[0].number=123;track.nrpn[0].value=512;
 auto engine=std::make_unique<Engine>();
 for(unsigned reload=0;reload<3;++reload){
  if(reload==2){track.expression_used=0;track.pitch_bend=8192;track.pressure=0;}
  assert(engine->stage_project(*project));
  float out[48];MidiEvent msg;
  unsigned programs=0,bends=0,pressure=0,nrpn=0;
  const unsigned cc[]={99,98,6,38,101,100},data[]={0,123,4,0,127,127};
  for(unsigned block=0;block<12;++block){
   engine->render(out,24);
   while(engine->pop_midi(msg)){
    if(msg.bytes[0]==0xc0){assert(msg.bytes[1]==2);++programs;}
    if(msg.bytes[0]==0xe0){assert(programs==1 && msg.bytes[1]==0 && msg.bytes[2]==(reload==2?64:76));++bends;}
    if(msg.bytes[0]==0xd0){assert(programs==1 && msg.bytes[1]==(reload==2?0:91));++pressure;}
    if(msg.bytes[0]==0xb0){
     assert(programs==1 && nrpn<6 && msg.bytes[1]==cc[nrpn] && msg.bytes[2]==data[nrpn]);
     ++nrpn;
    }
   }
  }
  assert(programs==1 && nrpn==6 && bends==1 && pressure==1);
 }
}
static void controller_backpressure(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 auto track=track_at(*project,0,0);
 track.instrument=Instrument::ExternalMidi;track.midi_channel=0;track.midi_program=2;
 track.midi_cc_used[0]=0x81;track.midi_cc[0]=1;track.midi_cc[7]=25;
 track.midi_cc_used[4]=1;track.midi_cc[32]=3;
 track.expression_used=3;track.pitch_bend=9728;track.pressure=91;
 track.nrpn[0]={123,512,true,false};
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*project));
 float audio[2];MidiEvent event;
 auto render=[&](){engine->render(audio,1);};
 render();while(engine->pop_midi(event)){}
 // Reapply the controls after a program change, without resending the bank.
 const uint8_t expected[][3]={
  {0xb0,0,1},{0xb0,32,3},{0xc0,5,0},{0xb0,7,25},
  {0xb0,99,0},{0xb0,98,123},{0xb0,6,4},{0xb0,38,0},{0xb0,101,127},{0xb0,100,127},
  {0xe0,0,76},{0xd0,91,0}
 };
 auto check=[&](const MidiEvent& message,unsigned index){
  assert(message.length==((index==2 || index==11)?2:3));
  for(unsigned j=0;j<message.length;++j)assert(message.bytes[j]==expected[index][j]);
 };
 assert(engine->submit({CommandType::SetMidiProgram,0,0,5}));render();
 for(unsigned i=2;i<12;++i){assert(engine->pop_midi(event));check(event,i);}
 assert(!engine->pop_midi(event));
 // Leave room for only Bank MSB before hitting the Note Off reserve.
 for(unsigned batch=0;batch<8;++batch){
  for(unsigned i=0;i<(batch?248u:247u);++i)assert(engine->submit({CommandType::SendMidiCC,0,9,1}));
  render();
 }
 assert(engine->start_midi_capture());
 assert(engine->submit({CommandType::ResendMidiState,0,0,0}));render();render();
 assert(!engine->midi_capture_failed() && !engine->midi_dropped());
 for(unsigned i=0;i<1983;++i){assert(engine->pop_midi(event));assert(event.bytes[1]==9);}
 assert(engine->pop_midi(event));check(event,0);
 assert(!engine->pop_midi(event));
 render();render();
 for(unsigned i=1;i<12;++i){assert(engine->pop_midi(event));check(event,i);}
 assert(!engine->pop_midi(event));
 assert(engine->stop_midi_capture());render();
 MidiCaptureEvent captured;
 assert(engine->pop_midi_capture(captured) && captured.kind==1);
 for(unsigned i=0;i<12;++i){
  assert(engine->pop_midi_capture(captured) && !captured.kind);
  check(captured.event,i);
 }
 assert(engine->pop_midi_capture(captured) && captured.kind==2);
 assert(!engine->pop_midi_capture(captured) && !engine->midi_capture_failed());
}
static void locked_program_controls(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 auto track=track_at(*project,0,0);
 track.instrument=Instrument::ExternalMidi;track.midi_channel=0;track.midi_program=2;
 track.midi_cc_used[0]=128;track.midi_cc[7]=25;
 auto& sound=project->sounds[0];
 sound.instrument=Instrument::ExternalMidi;sound.midi_program=5;
 sound.midi_cc_used[0]=128;sound.midi_cc[7]=25;
 track.steps[0].enabled=true;track.steps[0].sound=0;
 auto engine=std::make_unique<Engine>();assert(engine->stage_project(*project));
 float audio[48];MidiEvent event;
 engine->render(audio,0);while(engine->pop_midi(event)){}
 assert(engine->submit({CommandType::Start,0,0,0}));
 engine->render(audio,24);

 // The locked patch needs its own volume even when the base patch used
 // the same value. The first note must hear the new setting.
 unsigned phase=0;
 while(engine->pop_midi(event)){
  if(event.bytes[0]>=0xf0)continue;
  if(phase==0)assert(event.bytes[0]==0xc0 && event.bytes[1]==5);
  if(phase==1)assert(event.bytes[0]==0xb0 && event.bytes[1]==7 && event.bytes[2]==25);
  if(phase==2)assert(event.bytes[0]==0x90);
  ++phase;
 }
 assert(phase==3);
}
static void live_controller_reset(){
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);
 auto track=track_at(*project,0,0);
 track.instrument=Instrument::ExternalMidi;
 track.midi_channel=0;track.midi_program=2;
 track.midi_cc_used[0]|=128;track.midi_cc[7]=25;
 auto& macro=project->macros[0];
 macro.active=true;macro.value=1;
 macro.routes[0]={true,135,1,0,100,LayerMode::Replace};
 auto engine=std::make_unique<Engine>();
 assert(engine->stage_project(*project));
 auto expect=[&](int volume,bool program){
  float out[48];MidiEvent msg;
  int cc=0,pc=0;
  for(unsigned i=0;i<12;++i){
   engine->render(out,24);
   while(engine->pop_midi(msg)){
    if(msg.bytes[0]==0xb0 && msg.bytes[1]==7){assert(msg.bytes[2]==volume);++cc;}
    if(msg.bytes[0]==0xc0){assert(msg.bytes[1]==2);++pc;}
   }
  }
  assert(cc==(volume>=0) && pc==int(program));
 };
 expect(100,true);
 assert(engine->submit({CommandType::ResetLive,0,0,0}));
 expect(25,false);
 assert(engine->submit({CommandType::GestureRecord,0,0,1}));
 assert(engine->submit({CommandType::ResetLive,0,0,0}));
 expect(-1,false);
 EngineEvent event;int gesture=-1;
 while(engine->pop_event(event))if(event.type==EngineEventType::GestureState)gesture=event.value;
 assert(gesture==0);
 assert(engine->submit({CommandType::ResetLive,0,0,0}));
 expect(-1,false);
 assert(engine->submit({CommandType::SetInstrument,0,0,unsigned(Instrument::Empty)}));
 expect(-1,false);
 assert(engine->submit({CommandType::SetInstrument,0,0,unsigned(Instrument::ExternalMidi)}));
 expect(25,true);
}

static void live_arp_order(){
 // Compare every rank with the sorted (pitch, slot) sequence. Include
 // octave collisions, repeated pitches, non-contiguous slots and MIDI 127.
 uint8_t slots[144],notes[144];
 for(unsigned count:{1u,7u,72u,144u})for(unsigned octaves=1;octaves<=4;++octaves){
  LiveArp arp;
  std::vector<std::pair<unsigned,unsigned>> expected;
  for(unsigned i=0;i<count;++i){
   unsigned slot=slots[i]=uint8_t(count<100?2*i:i);
   unsigned key=notes[slot]=uint8_t(i%5==0?(count==1?48:127):i%5==1?60:i%5==2?72:(i*31)%91);
   arp.add(key,octaves);
   for(unsigned o=0;o<octaves && key+12*o<=127;++o)expected.emplace_back(key+12*o,slot);
  }
  std::sort(expected.begin(),expected.end());
  unsigned n=unsigned(expected.size());
  for(unsigned direction=0;direction<4;++direction){
   uint32_t seed=12345,reference=seed;
   for(unsigned i=0;i<=2*n;++i){
    unsigned rank=i%n;
    if(direction==1)rank=n-1-rank;
    if(direction==2 && n>1){rank=i%(2*n-2);if(rank>=n)rank=2*n-2-rank;}
    if(direction==3)rank=next_random(reference)%n;
    unsigned slot=0,offset=0;
    assert(arp.select(slots,count,[&](unsigned s){return notes[s];},octaves,direction,i,seed,slot,offset));
    assert(seed==reference && slot==expected[rank].second && notes[slot]+offset==expected[rank].first);
   }
  }
 }
}

int main(){
 live_arp_order();
 reload_controllers();controller_backpressure();locked_program_controls();live_controller_reset();
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);auto e=std::make_unique<Engine>(8000);assert(e->stage_project(*p));float frame[2];e->render(frame,0);MidiEvent packet;while(e->pop_midi(packet)){}EngineEvent event;while(e->pop_event(event)){}
 for(auto command:{CommandType::Start,CommandType::Stop,CommandType::Continue}){
  assert(e->submit({command,0,0,0}));unsigned transport=0;bool received=false;
  for(unsigned round=0;round<16;++round){e->render(frame,1);while(e->pop_midi(packet)){if(packet.bytes[0]==0xfa || packet.bytes[0]==0xfb || packet.bytes[0]==0xfc){++transport;packet.sample=e->samples_rendered();assert(e->receive_midi({packet.sample,packet.cable,1,{packet.bytes[0],0,0}},0));received=true;}}}
  assert(received && transport==1); // A DIN cable cannot create a transport storm.
 }
 for(uint8_t status:{uint8_t(0xfa),uint8_t(0xfb),uint8_t(0xfc)}){
  while(e->pop_event(event)){}MidiPacket in{e->samples_rendered(),0,1,{status,0,0}};assert(e->receive_midi(in,0));e->render(frame,1);bool applied=false;
  while(e->pop_event(event))if(event.type==EngineEventType::Transport){assert(event.value==(status==0xfa?1:status==0xfb?2:0));applied=true;}
  assert(applied);
  while(e->pop_midi(packet))assert(packet.bytes[0]!=0xfa && packet.bytes[0]!=0xfb && packet.bytes[0]!=0xfc);
 }
 std::puts("MIDI transport: local output once, loopback converges, received transport applied without echo");
}
