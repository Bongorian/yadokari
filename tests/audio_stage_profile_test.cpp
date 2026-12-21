#include "audio_stage_profile.h"
#include "audio_deadline_trace.h"
#include <cassert>
#include <thread>

static void deadlines(){
 using Trace=groove::AudioDeadlineTrace;
 Trace trace;
 Trace::Event buffer[2];
 trace.reset(buffer,2);
 trace.begin(5);
 trace.record(0,0,500,1,2,3,4,160,30,2);
 trace.record(1,UINT32_MAX,501,1,2,3,4,161,30,2);
 assert(!trace.next());
 assert(trace.seal()==1 && !trace.lost());
 trace.begin(6);
 trace.record(0,512,600,2,3,4,5,162,30,2);
 trace.record(1,1200,700,3,4,5,6,163,30,2);
 auto* e=trace.next();
 assert(e && e->scenario==5 && e->block==1 && e->start_us==UINT32_MAX);
 assert(e->elapsed_us==501 && e->tracks==3 && e->lead_frames==161 && e->visual_us==30 && e->fir_late==2 && trace.drained());
 assert(trace.seal()==1 && trace.lost()==1);
 e=trace.next();
 assert(e && e->scenario==6 && e->elapsed_us==600 && !trace.next());

 groove::AudioWindowGate gate;
 assert(!gate.enter());
 for(unsigned pass=0;pass<2;++pass){
  gate.open();
  assert(gate.enter() && !gate.enter());
  std::thread worker([&]{
   trace.begin(pass);
   trace.record(0,1,601,2,3,4,5,164,30,2);
   gate.leave();
  });
  gate.close();
  assert(!gate.enter() && trace.seal()==0 && trace.lost()==1);
  worker.join();
 }
}
static uint32_t tick(){return 0;}
int main(){deadlines();groove::AudioStageProfile p;assert(!p.sample());p.begin(tick);assert(p.sample()==tick);p.record(3,4,8,2);for(unsigned i=0;i<63;++i)assert(!p.sample());assert(p.sample()==tick);p.record(1,9,2,4);auto s=p.end();assert(s.calls==2 && s.control==4 && s.events==13 && s.tracks==10 && s.output==6);assert(s.max_control==3 && s.max_events==9 && s.max_tracks==8 && s.max_output==4);assert(s.max_total==17 && s.peak_control==3 && s.peak_events==4 && s.peak_tracks==8 && s.peak_output==2);assert(!p.sample());p.begin(tick,63);unsigned even=0,odd=0;for(unsigned i=0;i<127;++i)if(p.sample()){if(i%2)++odd;else ++even;}assert(even==2 && odd==1);p.end();}
