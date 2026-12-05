#pragma once
#include <math.h>
#include "Control/phasor.h"
#include "Utility/dsp.h"
#include "alloc_policy.h"
namespace groove {
class PitchShiftStereo {
 // Both crossfade heads read the same stereo input history. Keep the original
 // 16k wrap: a fractional delay below one reads across the write cursor.
 static constexpr unsigned kHistory=16384,kWindow=2048;
 struct Frame {float l,r;};
 struct State {Frame history[kHistory]{};};
 daisysp::Phasor phase_[2];
 unsigned write_=0,rate_=48000;
 State* state_=nullptr;unsigned fresh_=0;int shift_=100;bool owned_=false,bound_=false;
public:
 // Slot ownership and all history storage are established before rendering.
 class Pool {
  friend class PitchShiftStereo;State* states_=nullptr;unsigned count_=0;
 public:
  explicit Pool(unsigned count):states_(count?alloc_array<State>(count):nullptr),count_(states_?count:0){}
  ~Pool(){delete[] states_;}Pool(const Pool&)=delete;Pool& operator=(const Pool&)=delete;
  unsigned count()const{return count_;}
 };
 static constexpr unsigned state_bytes(){return sizeof(State);}
 PitchShiftStereo()=default;
 ~PitchShiftStereo(){if(owned_)delete state_;}
 // Control owner only, before init/render. A failed pool bind must not fall
 // back to per-slot allocation and publish a partially provisioned engine.
 void bind(Pool& pool,unsigned index){if(owned_)delete state_;owned_=false;bound_=true;state_=index<pool.count_?pool.states_+index:nullptr;}
 PitchShiftStereo(const PitchShiftStereo&)=delete;PitchShiftStereo& operator=(const PitchShiftStereo&)=delete;
 bool ready()const{return state_!=nullptr;}
 void init(unsigned rate){
  if(!state_ && !bound_){state_=alloc_new<State>();owned_=state_!=nullptr;}
  if(!state_)return;
  rate_=rate;
  __builtin_memset(state_->history,0,sizeof(state_->history));
  write_=0;
  phase_[0].Init(float(rate),0,0);
  phase_[1].Init(float(rate),0,PI_F);
  reset();
 }
 void reset(){fresh_=0;shift_=100;}
 void process(float& left,float& right,int shift){
  if(!state_)return;
  if(shift_!=shift){
   float ratio=pow(2.f,float(shift)/12.f);
   float frequency=(ratio-1.f)*float(rate_)/kWindow;
   for(auto& phase:phase_)phase.SetFreq(frequency);
   shift_=shift;
  }
  state_->history[write_]={left,right};
  write_=(write_-1)&(kHistory-1);
  Frame sum{};
  for(auto& phase:phase_){
   float fade=1.f-phase.Process();
   float delay=fade*(kWindow-1);
   unsigned whole=unsigned(delay);
   float fraction=delay-float(whole);
   float gain=sinf(fade*PI_F);
   const Frame& a=state_->history[(write_+whole)&(kHistory-1)];
   const Frame& b=state_->history[(write_+whole+1)&(kHistory-1)];
   sum.l+=(a.l+(b.l-a.l)*fraction)*gain;
   sum.r+=(a.r+(b.r-a.r)*fraction)*gain;
  }
  if(fresh_<2304)++fresh_;
  float wet=fresh_<=2048?0:float(fresh_-2048)/256;
  left+=(sum.l-left)*wet;
  right+=(sum.r-right)*wet;
 }
};
}
