#pragma once
#include <stdint.h>

namespace groove {
// One render owner. Only the control task can open or close a window.
// Closing prevents new entries and waits at most for the current render.
// The worker never waits for the task, even at a window boundary.
class AudioWindowGate {
 uint32_t state_=0;
 static constexpr uint32_t enabled=1,busy=2;
public:
 void open(){__atomic_store_n(&state_,enabled,__ATOMIC_RELEASE);}
 bool enter(){
  uint32_t expected=enabled;
  return __atomic_load_n(&state_,__ATOMIC_RELAXED)==enabled &&
         __atomic_compare_exchange_n(&state_,&expected,enabled|busy,false,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
 }
 void leave(){__atomic_fetch_and(&state_,~busy,__ATOMIC_RELEASE);}
 void close(){
  __atomic_fetch_and(&state_,~enabled,__ATOMIC_ACQ_REL);
  while(__atomic_load_n(&state_,__ATOMIC_ACQUIRE)&busy){}
 }
};

// Only the worker writes the open suffix. The control task publishes it
// after closing the gate and can read the sealed prefix during another case.
class AudioDeadlineTrace {
public:
 struct Event {
  uint32_t scenario,block,start_us,elapsed_us,control,events,tracks,output,lead_frames,visual_us,fir_late;
 };
 static constexpr unsigned budget_us=500;
 // A 10 s window can contain fewer than 20000 non-overlapping late
 // renders. Reserve extra space for the control task's end-of-window lag.
 static constexpr unsigned capacity=19*20480;
 // Allocate on demand. Only initialized records are ever published.
 struct Storage {
  Storage() {} // Avoid clearing the entire worst-case buffer when arming.
  Event events[capacity];
 };
 void reset(Event* events,unsigned size){
  events_=events;size_=size;written_=published_=read_=lost_=0;
 }
 void begin(unsigned scenario){scenario_=scenario;first_=written_;lost_=0;}
 void record(unsigned block,unsigned at,unsigned elapsed,unsigned control,unsigned events,
             unsigned tracks,unsigned output,unsigned lead,unsigned visual,unsigned late){
  if(elapsed<=budget_us)return;
  if(written_==size_){++lost_;return;}
  events_[written_++]={scenario_,block,at,elapsed,control,events,tracks,output,lead,visual,late};
 }
 unsigned seal(){published_=written_;return published_-first_;}
 unsigned lost()const{return lost_;}
 const Event* next(){return read_<published_?events_+read_++:nullptr;}
 bool drained()const{return read_==published_;}
private:
 Event* events_=nullptr;
 unsigned size_=0,written_=0,published_=0,read_=0,first_=0,lost_=0,scenario_=0;
};
}
