#include "engine.h"
#include "performance.h"
#include "project_codec.h"
#include "future_factory_presets.h"
#include <memory>
#include <cassert>
#include <cstdio>
using namespace groove;
// The scalar reference always recalculates the recipe and smooths every
// sample. Exercise static holds, edits between control ticks, bends and reuse.
class ReferenceAdditive:public SpectralEnvelope {
 daisysp::HarmonicOscillator<16> oscillator_;
 float amps_[16]{},targets_[16]{},motion_=0;unsigned frame_=0;
 void recipe(const float* p,float* out,float motion){
  float sum=0;
  for(unsigned i=0;i<16;++i){
   const float n=float(i+1),d=(n-p[2]-motion*4)/p[3];
   const float parity=i&1?fminf(1,2*p[1]):fminf(1,2*(1-p[1]));
   out[i]=p[9+i]*powf(n,-2*(1-p[0]))*expf(-.5f*d*d)*parity;
   sum+=out[i];
  }
  if(sum>0)for(unsigned i=0;i<16;++i)out[i]*=.95f/sum;
 }
public:
 ReferenceAdditive(){__builtin_memset(static_cast<void*>(&oscillator_),0,sizeof oscillator_);}
 void trigger(const float* p){
  oscillator_.Init(rate_);envelope_.Init(rate_);envelope_parameters(p);active_=true;
  motion_=0;frame_=0;recipe(p,amps_,0);oscillator_.SetAmplitudes(amps_);
 }
 void parameters(const float* p){envelope_parameters(p);}
 float next(const float* p,float hz,bool gate){
  if(!active_ || !envelope_next(gate))return 0;
  if((frame_++&63)==0)recipe(p,targets_,sinf(motion_*6.2831853f)*p[4]);
  for(unsigned i=0;i<16;++i)amps_[i]+=(targets_[i]-amps_[i])*.01f;
  oscillator_.SetAmplitudes(amps_);oscillator_.SetFreq(fminf(hz,rate_*.45f));
  motion_+=.3f/rate_;if(motion_>=1)motion_-=1;
  return oscillator_.Process()*level_*.72f*.4f;
 }
};
static void check_additive_updates(){
 AdditiveState state;AdditiveVoice voice;ReferenceAdditive reference;voice.init(48000);
 for(unsigned i=0;i<65536;++i){
  const unsigned frame=i%32768;
  if(frame==0){voice.trigger(.72f,state.values);reference.trigger(state.values);}
  if(frame==13 || frame==63 || frame==13001 || frame==19314){
   state.values[0]=frame==63?.28f:.8f;
   state.values[1]=.48f;state.values[2]=5;state.values[3]=6;
   state.values[4]=frame==13001?.7f:0;state.values[9+frame%16]=.21f;
   state.values[8]=.02f;voice.parameters(state.values);reference.parameters(state.values);
  }
  const float hz=frame<18000?440.f:float(850+frame%10000);
  const float a=voice.next(hz,frame<30000),b=reference.next(state.values,hz,frame<30000);
  assert(!__builtin_memcmp(&a,&b,sizeof a));
 }
}
int main(){
 check_additive_updates();
 AdditiveState a;a.values[8]=.005f;AdditiveVoice av;av.init(48000);av.trigger(1,a.values);double energy=0;for(unsigned i=0;i<8000;++i){float x=av.next(440,i<1000);assert(__builtin_isfinite(x));energy+=x*x;}assert(!av.active() && energy>.01);
 PhaseDistState d;d.values[8]=.005f;PhaseDistVoice dv;dv.init(48000);for(unsigned wave=0;wave<4;++wave){d.values[0]=float(wave);dv.trigger(1,d.values);double sum=0;for(unsigned i=0;i<8000;++i){float x=dv.next(440,i<1000);assert(__builtin_isfinite(x));sum+=x*x;}assert(!dv.active() && sum>.01);}
 d=PhaseDistState{};d.values[1]=.9f;d.values[2]=d.values[3]=0;d.values[7]=1;dv.trigger(1,d.values);double mean=0;for(unsigned i=0;i<72000;++i){float x=dv.next(440,true);if(i>=24000)mean+=x;}assert(fabs(mean/48000)<.001);
 auto p=std::make_unique<ProjectState>();auto out=std::make_unique<ProjectState>();auto e=std::make_unique<Engine>();float audio[256]{};
 for(unsigned k=11;k<15;++k){assert(make_future_factory_preset(*p,k));auto t=track_at(*p,0,0);snapshot_sound(p->sounds[255],t);ChunkBuffer bytes;assert(encode_project_buffer(bytes,*p));ChunkSource in{bytes.data,bytes.size,0};assert(decode_project(in,*out));ChunkBuffer again;assert(encode_project_buffer(again,*out));assert(bytes.size==again.size && !__builtin_memcmp(bytes.data,again.data,bytes.size));assert(e->stage_project(*p));e->render(audio,0);Command note{CommandType::MidiInput,0,60,0x90};note.scalar=100;assert(e->submit(note));double sum=0;for(unsigned n=0;n<40;++n){e->render(audio,128);for(float x:audio){assert(__builtin_isfinite(x));sum+=x*x;}}assert(sum>.001);auto ui=std::make_unique<Performance>(*e,*p);ui->set_mode(UiMode::Synth);assert(ui->soft_key(2));assert(ui->knob_parameter(2)==engine_target(t.instrument,5));float before=engine_parameter_value(t,5);assert(ui->knob(2,1000));e->render(audio,0);assert(engine_parameter_value(t,5)>before);assert(ui->undo());e->render(audio,0);assert(engine_parameter_value(t,5)==before);}
 puts("ADDITIVE/PHASE DIST: finite audio/release, factory presets, GUID roundtrip, UI ADSR/Undo passed");
}
