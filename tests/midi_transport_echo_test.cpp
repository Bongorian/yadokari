#include "engine.h"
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

int main(){
 reload_controllers();live_controller_reset();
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
