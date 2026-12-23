#pragma once
#include "track_insert.h"

namespace groove {
// Off-line check shared by the firmware identity probe and host tests.
// The caller owns this scratch slot. No audio is sent to a physical output.
struct TalkProbeResult {
 unsigned delay[kTalkModels]{};
 float peak[kTalkModels]{};
 bool run(TrackInsertSlot& slot,float* storage){
  *this={};
  slot.bind_modulation(storage);
  for(unsigned model=0;model<kTalkModels;++model){
   const unsigned local=talk_type(model,false),input=talk_type(model,true);
   float reference[1024];
   for(unsigned source=0;source<2;++source){
    slot.init(48000);
    const unsigned type=source?input:local;
    // Settle the wet ramp before injecting a unit impulse.
    for(unsigned n=0;n<2048;++n){
     float l=0,r=0;slot.process(l,r,type,.65f,.35f,1);
    }
    for(unsigned n=0;n<1024;++n){
     const float pulse=n==0?.5f:0.f;
     float l=source?0.f:pulse,r=l;
     slot.process(l,r,type,.65f,.35f,1,source?pulse:0.f,source?pulse:0.f);
     if(!__builtin_isfinite(l) || l!=r)return false;
     if(!source)reference[n]=l;
     // The dry path differs on sample zero only.
     else if(n && l!=reference[n])return false;
     if(source && __builtin_fabsf(l)>1e-6f){
      if(!delay[model])delay[model]=n+1;
      peak[model]=__builtin_fmaxf(peak[model],__builtin_fabsf(l));
     }
    }
   }
   if(!delay[model] || peak[model]<.0001f)return false;
   --delay[model];
   // First arrival must traverse the full path, including the extra
   // frame in longer cells when the path does not divide evenly.
   static constexpr unsigned onset48k[]={16,14,12,7,32,59,323};
   static_assert(sizeof onset48k/sizeof *onset48k==kTalkModels);
   if(delay[model]!=onset48k[model])return false;
  }
  return true;
 }
};
}
