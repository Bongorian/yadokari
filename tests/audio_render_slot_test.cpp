#include "audio_render_slot.h"
#include <cassert>
#include <cstdio>
#include <thread>
struct Counter {unsigned value=0;};
static void render(void* context,float* main,float* cue,unsigned count){
 auto& counter=*static_cast<Counter*>(context);
 for(unsigned i=0;i<count;++i){float v=float(++counter.value);main[2*i]=v;main[2*i+1]=-v;cue[2*i]=v+1;cue[2*i+1]=-v-1;}
}
static void test_snapshot_reserve(){
 using Slot=groove::AudioRenderSlot;
 Slot slot;Counter counter;assert(slot.start(&counter,render));
 while(slot.process_one()){}assert(slot.available()==Slot::target);
 slot.snapshot_reserve(true);while(slot.process_one()){}assert(slot.available()==Slot::snapshot_target);
 slot.snapshot_reserve(false);float main[48],cue[48];unsigned expected=0;
 for(unsigned b=0;b<120;++b){
  slot.read(main,cue,24);
  for(unsigned i=0;i<24;++i){float v=float(++expected);assert(main[2*i]==v && main[2*i+1]==-v);}
  while(slot.process_one()){}
 }
 assert(!slot.missing() && slot.available()==Slot::target);
}
static void test_adaptive_lead(){
 using Slot=groove::AudioRenderSlot;
 struct Source{Slot slot; Counter counter; unsigned us=150; bool playing=true;} src;
 auto produce=[](void* ctx,float* l,float* r,unsigned n){
  auto& data=*static_cast<Source*>(ctx);
  render(&data.counter,l,r,n);
  data.slot.render_cost(data.us,data.playing);
 };
 auto& slot=src.slot;
 assert(slot.start(&src,produce));
 while(slot.process_one()){}
 assert(slot.available()==Slot::target);
 unsigned expected=0;
 auto play=[&](unsigned blocks,unsigned us){
  src.us=us;
  for(unsigned i=0;i<blocks;++i){
   float out[48],cue[48];slot.read(out,cue,24);
   for(unsigned f=0;f<24;++f){
    const float v=float(++expected);
    assert(out[2*f]==v && out[2*f+1]==-v && cue[2*f]==v+1 && cue[2*f+1]==-v-1);
   }
   while(slot.process_one()){}
  }
 };
 play(200,150);assert(slot.available()==Slot::target);
 play(400,150);assert(slot.available()==Slot::live_target);
 // Six-frame USB reads can drain half a quantum without dropping a sample.
 auto packets=[&](unsigned blocks,unsigned us){
  src.us=us;
  for(unsigned i=0;i<4*blocks;++i){
   float out[12],cue[12];slot.read(out,cue,6);
   for(unsigned f=0;f<6;++f){
    const float v=float(++expected);
    assert(out[2*f]==v && out[2*f+1]==-v && cue[2*f]==v+1 && cue[2*f+1]==-v-1);
   }
   while(slot.process_one()){}
   assert(slot.available()>=Slot::block*2);
  }
 };
 packets(300,150);assert(slot.target_frames()==Slot::light_target);
 src.playing=false;
 slot.project_inserts(15);packets(300,100);assert(slot.target_frames()==Slot::light_target);
 slot.project_inserts(16);packets(1,100);assert(slot.target_frames()==Slot::normal_target);
 packets(300,100);assert(slot.target_frames()==Slot::normal_target);
 // Dense playback restores its reserve without a missed deadline.
 packets(150,346);assert(slot.target_frames()==Slot::normal_target);
 src.playing=true;slot.project_inserts(15);
 packets(150,346);assert(slot.target_frames()==Slot::normal_target);
 packets(150,385);assert(slot.target_frames()==Slot::target);
 packets(350,320);assert(slot.target_frames()==Slot::normal_target);
 slot.project_inserts(16);packets(150,325);assert(slot.target_frames()==Slot::target);
 packets(350,320);assert(slot.target_frames()==Slot::target);
 packets(300,310);assert(slot.target_frames()==Slot::dense_target);
 packets(1,501);assert(slot.target_frames()==Slot::target);
 packets(860,310);assert(slot.target_frames()==Slot::target);
 packets(200,310);assert(slot.target_frames()==Slot::dense_target);
 // A recurring attack after the hold expires must still have headroom.
 packets(1200,270);assert(slot.target_frames()==Slot::dense_target);
 packets(1,600);assert(slot.target_frames()==Slot::target);
 packets(1200,260);assert(slot.target_frames()==Slot::dense_target);
 packets(350,249);assert(slot.target_frames()==Slot::normal_target);
 packets(150,270);assert(slot.target_frames()==Slot::dense_target);
 src.playing=false;
 packets(350,280);assert(slot.target_frames()==Slot::normal_target);
 src.playing=true;
 packets(1,558);assert(slot.target_frames()==Slot::target);
 slot.project_inserts(0);packets(850,145);assert(slot.target_frames()==Slot::light_target);
 packets(100,190);assert(slot.target_frames()==Slot::light_target);
 slot.reference_lead(true);packets(100,120);assert(slot.target_frames()==Slot::live_target);
 slot.reference_lead(false);packets(300,120);assert(slot.target_frames()==Slot::light_target);
 packets(100,220);assert(slot.target_frames()==Slot::live_target);
 play(150,290);assert(slot.available()==Slot::normal_target);
 play(150,390);assert(slot.available()==Slot::target);
 play(650,100);assert(slot.available()==Slot::live_target);
 play(1,850);assert(slot.available()==Slot::target);
 play(650,120);assert(slot.available()==Slot::live_target);
 slot.snapshot_reserve(true);play(1,100);assert(slot.available()==Slot::snapshot_target);
 slot.snapshot_reserve(false);play(100,100);assert(slot.available()==Slot::live_target);
 assert(slot.missing()==0);
 slot.request_stop();assert(slot.process_one() && slot.stopped());
 assert(slot.start(&src,produce));while(slot.process_one()){}
 assert(slot.available()==Slot::target);
}
int main(){
 test_adaptive_lead();
 test_snapshot_reserve();
 groove::AudioRenderSlot slot;Counter counter;assert(slot.start(&counter,render));
 std::thread producer([&]{while(!slot.stopped()){if(!slot.process_one())std::this_thread::yield();}});
 unsigned expected=1;float main[128],cue[128];
 while(expected<=500000){unsigned n=slot.available();if(!n){std::this_thread::yield();continue;}if(n>31)n=31;slot.read(main,cue,n);for(unsigned i=0;i<n;++i){assert(main[i*2]==float(expected));assert(main[i*2+1]==-float(expected));assert(cue[i*2]==float(expected+1));assert(cue[i*2+1]==-float(expected+1));++expected;}}
 slot.request_stop();while(!slot.stopped())std::this_thread::yield();producer.join();assert(slot.missing()==0);
 Counter second;assert(slot.start(&second,render));assert(slot.process_one());slot.read(main,cue,31);assert(slot.missing()==7);for(unsigned i=24;i<31;++i)assert(main[2*i]==0 && cue[2*i]==0);slot.request_stop();assert(slot.process_one());assert(slot.stopped());
 puts("audio render slot ownership, ordering, restart, and underrun passed");
}
