#pragma once

namespace groove {
// The float recurrence can reach a fixed point a few ULPs from its target.
// Keep that exact value until a control edit wakes the bank.
class MixerSmoothing {
 bool moving_=true;
 template<unsigned N> static void step(float* current,const float* target){
  for(unsigned i=0;i<N;++i)current[i]=next(current[i],target[i]);
 }
public:
 static float next(float value,float target){return value+(target-value)*.005f;}
 static bool changed(float previous,float value){return __builtin_memcmp(&previous,&value,sizeof(value))!=0;}
 void wake(){moving_=true;}
 template<unsigned N> void advance(float* current,const float* target,bool checkpoint){
  if(!moving_)return;
  if(!checkpoint){step<N>(current,target);return;}
  float previous[N];
  __builtin_memcpy(previous,current,sizeof(previous));
  step<N>(current,target);
  moving_=__builtin_memcmp(previous,current,sizeof(previous))!=0;
 }
};
}
