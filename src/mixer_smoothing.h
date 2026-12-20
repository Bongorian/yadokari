#pragma once

namespace groove {
// A live launch samples its duration at the launch boundary. The end
// point can move with automation, but the ramp always ends on time.
template<unsigned N> struct SceneGlide {
 float start[N]{},step=0;
 unsigned remaining=0;
 void begin(const float* current,unsigned frames){
  remaining=frames;
  if(!frames)return;
  __builtin_memcpy(start,current,sizeof start);
  step=1.f/frames;
 }
 void advance(float* current,const float* target){
  const float old_weight=float(--remaining)*step;
  for(unsigned i=0;i<N;++i)current[i]=target[i]+(start[i]-target[i])*old_weight;
 }
};

// The float recurrence can reach a fixed point a few ULPs from its target.
// Keep that exact value until a control edit wakes the bank.
class MixerSmoothing {
 bool moving_=true;
 template<unsigned N> static void step(float* current,const float* target,float alpha){
  for(unsigned i=0;i<N;++i)current[i]+=(target[i]-current[i])*alpha;
 }
public:
 static float next(float value,float target){return value+(target-value)*.005f;}
 static bool changed(float previous,float value){return __builtin_memcmp(&previous,&value,sizeof(value))!=0;}
 void wake(){moving_=true;}
 template<unsigned N> void advance(float* current,const float* target,bool checkpoint,float alpha=.005f){
  if(!moving_)return;
  if(!checkpoint){step<N>(current,target,alpha);return;}
  float previous[N];
  __builtin_memcpy(previous,current,sizeof(previous));
  step<N>(current,target,alpha);
  moving_=__builtin_memcmp(previous,current,sizeof(previous))!=0;
 }
};
}
