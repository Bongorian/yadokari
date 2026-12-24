#pragma once

namespace groove {
// Only the audio owner changes these values. Independent ramps let an
// encoder ride one bus without prolonging another bus's fade to silence.
struct OutputGains {
 struct Ramp {
  float value=0,goal=0,delta=0;
  unsigned left=0;
  void set(float next,unsigned frames){
   if(!frames){value=goal=next;left=0;return;}
   if(next==goal)return;
   goal=next;left=frames;delta=(goal-value)/float(frames);
  }
  void advance(){
   if(left)value=--left?value+delta:goal;
  }
 };
 Ramp main,cue,preview,monitor_main,monitor_cue;
 template<class Routing> void set(const Routing& route,unsigned frames){
  main.set(route.main,frames);cue.set(route.cue,frames);preview.set(route.preview,frames);
  monitor_main.set(route.monitor_bus&1?route.monitor:0,frames);
  monitor_cue.set(route.monitor_bus&2?route.monitor:0,frames);
  remaining=main.left || cue.left || preview.left || monitor_main.left || monitor_cue.left;
 }
 void advance(){
  if(!remaining)return;
  main.advance();cue.advance();preview.advance();monitor_main.advance();monitor_cue.advance();
  remaining=main.left || cue.left || preview.left || monitor_main.left || monitor_cue.left;
 }
private:
 bool remaining=false;
};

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
 // Most pad and insert parameters remain fixed after note-on. Keep
 // the single flag test at the call site even in size-tuned builds.
 template<unsigned N> __attribute__((always_inline)) inline void advance(
     float* current,const float* target,bool checkpoint,float alpha=.005f){
  if(moving_)advance_moving<N>(current,target,checkpoint,alpha);
 }
private:
 template<unsigned N> void advance_moving(float* current,const float* target,bool checkpoint,float alpha){
  if(!checkpoint){step<N>(current,target,alpha);return;}
  float previous[N];
  __builtin_memcpy(previous,current,sizeof(previous));
  step<N>(current,target,alpha);
  moving_=__builtin_memcmp(previous,current,sizeof(previous))!=0;
 }
};
}
