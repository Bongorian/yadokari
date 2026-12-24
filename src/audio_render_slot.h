#pragma once
#include <stdint.h>
namespace groove {
// One core owns the renderer; the USB interrupt consumes interleaved stereo
// frames without waiting. Storage and object remain alive through stop_ack.
//
// Restart call-order contract (SPEC section 8, item m5):
//  1. start() may only be called while stopped()==true. It resets the
//     read/write cursors and the missing counter before publishing the
//     active state, so a (re)start always begins from an empty slot.
//  2. The owner starts the consuming device only after start() returned
//     true and the slot has been prefilled (available() >= block; the USB
//     owner waits for target frames with a bounded timeout).
//  3. To stop, the owner calls request_stop() and must keep the context
//     object and this slot alive until stopped()==true: the render core
//     acknowledges through process_one(), and read() may still drain the
//     frames that were published before the acknowledgement.
//  4. start() after a stop follows the same order; calling start() while
//     active or while a stop is unacknowledged fails (returns false)
//     instead of disturbing the in-flight stream.
class AudioRenderSlot {
 public:
 using Render=void (*)(void*,float*,float*,unsigned);
 // Start with 4 ms to fill the device before the first interrupt.
 // Only the lead changes. Rendering always uses full 24-frame quanta.
 static constexpr unsigned capacity=512, target=192, block=24, snapshot_target=384;
 static constexpr unsigned light_target=84, live_target=96, normal_target=144;
 // A 144-frame target starts work near 120 frames. At 48 kHz a
 // 600 us attack would leave 1.9 ms. Keep one more quantum in reserve
 // when a busy insert chain leaves the high-load tier.
 static constexpr unsigned dense_target=normal_target+block;
 static_assert(dense_target<target && (dense_target-block)*1000/48>=2000+750);
 static_assert(light_target%6==0 && light_target>=3*block+6,"USB packet alignment and reserve");
 static_assert(live_target%block==0 && normal_target%block==0 && target%block==0,"whole quanta only");
 static_assert(snapshot_target+block<=capacity,"render-ahead must fit the fixed ring");
 // Producer requests a temporary lead while preparing a multi-TEXTURE bank.
 // The render core owns the tail counter. The USB reader always consumes the
 // same samples in order, and the normal lead returns by draining the queue.
 void snapshot_reserve(bool active){
  __atomic_store_n(&snapshot_,active,__ATOMIC_RELEASE);wake();
 }
 // Only the producer calls this, once per completed quantum. A low
 // watermark or severe spike restores headroom immediately. Shortening
 // requires four quiet 32 ms windows, and never discards queued audio.
 void render_cost(unsigned us,bool playing=true){
  // A stopped graph cannot predict its first chord from idle render time.
  // Fill one extra millisecond ahead of PLAY on dense arrangements.
  const bool staging=dense_ && !playing;
  if(staging && lead_<normal_target){
   set_target(normal_target);
   cost_=count_=quiet_=0;
  }
  // Dense chains can fall below the mean threshold between attacks.
  // Hold the full lead for twelve windows after a late quantum. The
  // four quiet windows below then cover half a second in total at 48 kHz.
  const bool late_chain=dense_ && playing && us>500;
  if(!playing)hold_windows_=0;
  if(late_chain)hold_windows_=12;
  if(late_chain || us>=750 || (prefilled_ && start_lead_<block*2)){
   set_target(target);
   cost_=count_=quiet_=0;
   return;
  }
  cost_+=us;
  if(++count_<64)return;
  const unsigned average=cost_/64;
  cost_=count_=0;
  if(hold_windows_){--hold_windows_;return;}
  unsigned next=lead_;
  const bool reference=__atomic_load_n(&reference_,__ATOMIC_RELAXED);
  // Rebuild the reserve between synchronized insert attacks, before
  // the first late block. Keep a separate release threshold so a
  // fluctuating chain cannot toggle the lead on every cost window.
  const bool dense_playback=dense_ && playing;
  if(average>=(dense_playback?325u:360u))next=target;
  else if(dense_playback && average>=270 && lead_<dense_target)next=dense_target;
  else if(average>=270 && lead_<=live_target)next=normal_target;
  else if((average>=205 || reference) && lead_==light_target)next=live_target;
  if(next>lead_){quiet_=0;set_target(next);return;}
  if(lead_==target && average<(dense_playback?315u:325u))
   next=dense_playback && average>=250?dense_target:normal_target;
  else if(lead_==dense_target && (!dense_playback || average<250))next=normal_target;
  else if(lead_==normal_target && !staging && average<235)next=live_target;
  else if(lead_==live_target && average<175 && !reference)next=light_target;
  if(next==lead_)quiet_=0;
  else if(++quiet_==4){quiet_=0;set_target(next);}
 }
 // Set by the audio owner when adopting a project. Keep the control
 // thread out of the lead controller, even on a cancelled project load.
 void project_inserts(unsigned active){dense_=active>=16;hold_windows_=0;}
 // Diagnostic A/B comparison only. Never bypass the load or reserve guards.
 void reference_lead(bool enabled){__atomic_store_n(&reference_,enabled,__ATOMIC_RELAXED);}
 unsigned target_frames()const{
  if(__atomic_load_n(&snapshot_,__ATOMIC_ACQUIRE))return target;
  return __atomic_load_n(&published_target_,__ATOMIC_ACQUIRE);
 }
 bool start(void* context,Render render){
  if(!context || !render || __atomic_load_n(&state_,__ATOMIC_ACQUIRE)!=0)return false;
  __atomic_store_n(&snapshot_,false,__ATOMIC_RELAXED);tail_=0;
  reference_lead(false);dense_=false;hold_windows_=0;
  cost_=count_=quiet_=start_lead_=0;prefilled_=false;set_target(target);
  context_=context;render_=render;__atomic_store_n(&read_,0u,__ATOMIC_RELAXED);__atomic_store_n(&write_,0u,__ATOMIC_RELAXED);__atomic_store_n(&missing_,0u,__ATOMIC_RELAXED);__atomic_store_n(&state_,1u,__ATOMIC_RELEASE);wake();return true;
 }
 void request_stop(){__atomic_store_n(&state_,2u,__ATOMIC_RELEASE);wake();}
 bool stopped()const{return __atomic_load_n(&state_,__ATOMIC_ACQUIRE)==0;}
 bool active()const{return __atomic_load_n(&state_,__ATOMIC_ACQUIRE)==1;}
 unsigned available()const{unsigned r=__atomic_load_n(&read_,__ATOMIC_ACQUIRE),w=__atomic_load_n(&write_,__ATOMIC_ACQUIRE),n=w-r;return n<=capacity?n:0;}
 unsigned missing()const{return __atomic_load_n(&missing_,__ATOMIC_RELAXED);}
 // Returns true for work or a stop acknowledgement, false when idle/full.
 bool process_one(){
  unsigned state=__atomic_load_n(&state_,__ATOMIC_ACQUIRE);
  if(state==2){__atomic_store_n(&state_,0u,__ATOMIC_RELEASE);wake();return true;}
  if(state!=1)return false;
  unsigned w=__atomic_load_n(&write_,__ATOMIC_RELAXED),r=__atomic_load_n(&read_,__ATOMIC_ACQUIRE);
  const bool reserve=__atomic_load_n(&snapshot_,__ATOMIC_ACQUIRE);
  if(reserve)tail_=64; // cover the producer's UI copy and the new graph's first 32 ms
  const unsigned lead=tail_?snapshot_target:lead_;
  if(w-r>lead-block)return false;
  if(!reserve && tail_)--tail_;
  start_lead_=w-r;
  if(start_lead_>=target-block)prefilled_=true;
  float main[block*2],cue[block*2];render_(context_,main,cue,block);
  for(unsigned i=0;i<block;++i){Frame& f=frames_[(w+i)%capacity];f={main[2*i],main[2*i+1],cue[2*i],cue[2*i+1]};}
  __atomic_store_n(&write_,w+block,__ATOMIC_RELEASE);return true;
 }
 void read(float* main,float* cue,unsigned frames){
  unsigned r=__atomic_load_n(&read_,__ATOMIC_RELAXED),w=__atomic_load_n(&write_,__ATOMIC_ACQUIRE);unsigned count=w-r;if(count>frames)count=frames;
  for(unsigned i=0;i<count;++i){const Frame& f=frames_[(r+i)%capacity];main[2*i]=f.l;main[2*i+1]=f.r;cue[2*i]=f.cl;cue[2*i+1]=f.cr;}
  for(unsigned i=count;i<frames;++i)main[2*i]=main[2*i+1]=cue[2*i]=cue[2*i+1]=0;
  if(count<frames)__atomic_add_fetch(&missing_,frames-count,__ATOMIC_RELAXED);
  __atomic_store_n(&read_,r+count,__ATOMIC_RELEASE);wake();
 }
 private:
 unsigned hold_windows_=0,cost_=0,count_=0,quiet_=0,lead_=target,start_lead_=0,published_target_=target;
 bool prefilled_=false,reference_=false,dense_=false;
 void set_target(unsigned frames){
  lead_=frames;
  __atomic_store_n(&published_target_,frames,__ATOMIC_RELEASE);
 }
 static void wake(){
#if defined(__aarch64__)
  asm volatile("dsb ishst\n\tsev" ::: "memory");
#endif
 }
 struct Frame{float l,r,cl,cr;};Frame frames_[capacity]{};
 bool snapshot_=false;unsigned tail_=0;
 void* context_=nullptr;Render render_=nullptr;unsigned read_=0,write_=0,state_=0,missing_=0;
};
}
