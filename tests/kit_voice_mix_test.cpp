#include "kit_voice_mix.h"
#include <cassert>
#include <cmath>
#include <cstring>
int main(){
 groove::KitVoiceMix mixer;mixer.reset(1,1,0,0,0);
 const float alpha=1-std::exp(-1.0f/(48000*0.005f));
 float l=1,r=1,dl=0,dr=0,rl=0,rr=0;
 mixer.process(l,r,1,0,1,1,0.5f,alpha,dl,dr,rl,rr);
 assert(l>0.99f && r>0.99f && dl>0 && dl<0.01f);
 for(unsigned n=0;n<5000;++n){l=r=1;dl=dr=rl=rr=0;mixer.process(l,r,1,0,1,1,0.5f,alpha,dl,dr,rl,rr);}
 assert(l<0.001f && r<0.001f && mixer.pan>0.999f && mixer.delay>0.999f);
 // Reusing a voice starts at its new hit's base or locked values immediately.
 mixer.reset(1,0.5f,-1,0.25f,0.75f);l=r=1;dl=dr=rl=rr=0;
 mixer.process(l,r,1,0.5f,-1,0.25f,0.75f,alpha,dl,dr,rl,rr);
 assert(l==0.5f && r==0 && dl==0.125f && rl==0.375f && dr==0 && rr==0);
 // A fully-open filter tracks its input, avoiding stale state when closed.
 mixer.reset(1,1,0,0,0);l=r=0.8f;dl=dr=rl=rr=0;
 mixer.process(l,r,1,1,0,0,0,alpha,dl,dr,rl,rr);l=r=0.8f;
 mixer.process(l,r,0,1,0,0,0,alpha,dl,dr,rl,rr);assert(l>0.79f && r>0.79f);
 // Compare a block-checkpoint mixer to continuous control updates. Edit
 // between checkpoints, after the previous ramp has reached a fixed point.
 groove::KitVoiceMix reference;
 mixer.reset(.2f,.7f,-.15f,.1f,.3f);
 reference=mixer;
 bool slept=false;
 for(unsigned n=0;n<24000;++n){
  if(n==12007){assert(!mixer.moving);mixer.wake();}
  float cutoff=n<12007?.42f:1.f,pan=n<12007?.8f:-.5f;
  float a[]={float(int(n%23)-11)/12,float(int(n%37)-18)/20,.1f,.2f,.3f,.4f};
  float b[6];std::memcpy(b,a,sizeof a);
  reference.process(a[0],a[1],cutoff,.45f,pan,.3f,.1f,alpha,a[2],a[3],a[4],a[5]);
  mixer.render(b[0],b[1],cutoff,.45f,pan,.3f,.1f,alpha,n%24==0,b[2],b[3],b[4],b[5]);
  assert(!std::memcmp(a,b,sizeof a));
  slept|=!mixer.moving;
 }
 assert(slept && !mixer.moving);
}
