#pragma once
#include <math.h>
#include "creative_state.h"
#include "spectral_fft.h"
#include "instrument_types.h"
#include "wav_sampler.h"
#include "Effects/wavefolder.h"
namespace groove {
// Original bounded DSP. No vendor PCM, circuit/ROM emulation or audio-time allocation.
class CreativeVoice {
 static constexpr unsigned N=256;
 const SpectralFft256* fft_=&SpectralFft256::prepared();
 float phase_=0,mod_=0,gate_=0,low_=0,previous_=0;daisysp::Wavefolder folder_;uint32_t noise_=0x7319ab35;
 uint64_t age_=0,step_age_=0,step_frames_=1;unsigned step_=0,slot_=0,old_slot_=0,kind_=0;const uint8_t* reel_source_=nullptr;ISampleReader* reel_reader_=nullptr;uint32_t reel_rate_=0,reel_frames_=0;uint16_t reel_channels_=0,reel_bits_=0,reel_format_=0;float read_=0,old_read_=0,blend_=1,old_speed_=1,speed_=1;
 float reel_[4096]{};uint32_t tape_valid_[128]{};float tape_hz_=0;unsigned write_=0;bool initialized_=false;
 float magnitude_[N/2]{},phasor_re_[N/2]{},phasor_im_[N/2]{},ola_[N*2]{};unsigned fft_write_=0,ola_read_=0;bool frozen_=false,frame_pending_=false;float freeze_mix_=0;
 float ratio_=1,ratio_exp_=1e30f,decay_=1,decay_step_=1,decay_p3_=-2;unsigned ratio_age_=0,decay_age_=0;
 static float wrap(float x,float size){x=fmodf(x,size);return x<0?x+size:x;}
 static float pcm(WavView s,float pos){if((!s.data && !s.reader) || !s.frames)return 0;pos=wrap(pos,float(s.frames));unsigned a=unsigned(pos),b=(a+1)%s.frames;float f=pos-a;float v=0;for(unsigned ch=0;ch<s.channels;++ch){float x=wav_sample(s,a,ch),y=wav_sample(s,b,ch);v+=x+(y-x)*f;}return v/s.channels;}
 static float wave(unsigned shape,float p){p-=floorf(p);switch(shape%4){case 0:return sinf(p*6.283185307f);case 1:return p*2-1;case 2:return p<0.5f?1:-1;default:return 1-4*fabsf(p-0.5f);}}
 // The base reel is immutable until overdub. Seed only the cells touched
 // by the two play heads and write head, including on the attack sample.
 float tape_cell(unsigned index,WavView source,float rate){
  auto& flags=tape_valid_[index/32];const uint32_t bit=uint32_t(1)<<(index%32);
  if(!(flags&bit)){
   unsigned missed=source.reader?source.reader->underruns():0;
   reel_[index]=(source.data || source.reader)?pcm(source,float(index)*source.rate/rate):wave(0,float(index)*tape_hz_/rate);
   if(!source.reader || source.reader->underruns()==missed)flags|=bit;
  }
  return reel_[index];
 }
 uint32_t random(){noise_^=noise_<<13;noise_^=noise_>>17;noise_^=noise_<<5;return noise_;}
 // O-05: one spectral frame used to run entirely inside a single
 // sample (two 256-point FFTs plus ~127 atan2/powf/trig triples).
 // It is now split across the 64-sample hop - analysis at the hop
 // boundary, synthesis 32 samples later - halving the spike, and
 // the bin phase is kept as a unit phasor instead of an angle:
 // the hold rotation per frame is exactly k*90 degrees, so it is
 // exact sign/swap arithmetic, and atan2f/cosf/sinf leave the bin
 // loop entirely. The shift multiplier is frame-invariant and
 // hoisted; the Hann window comes from a table.
 // Tape uses the whole reel. During freeze, its first N samples hold the
 // analysis ring and the following disjoint spans hold one pending FFT.
 float* spectral_bins(){
  uintptr_t address=reinterpret_cast<uintptr_t>(reel_+N);
  return reinterpret_cast<float*>((address+63)&~uintptr_t(63));
 }
 void spectral_analyze(const float* p){
  float* bins=spectral_bins();float* work=bins+N;
  float* temp_re_=work+N;float* temp_im_=temp_re_+N/2;
  static_assert(4*N+16<=4096);
  const float* w=fft_->window();
  for(unsigned i=0;i<N;++i)bins[i]=reel_[(fft_write_+i)%N]*w[i];
  fft_->transform(bins,work,PFFFT_FORWARD);
  bool hold=p[0]>=0.5f;float tilt=(p[2]-0.5f)*2,shift=(p[1]-0.5f)*24;float shift_mult=powf(2,shift/12);for(unsigned i=0;i<N/2;++i){temp_re_[i]=0;temp_im_[i]=0;}for(unsigned k=1;k<N/2;++k){if(!hold || !frozen_){float mag=sqrtf(bins[2*k]*bins[2*k]+bins[2*k+1]*bins[2*k+1]);magnitude_[k]=mag;if(mag>0){phasor_re_[k]=bins[2*k]/mag;phasor_im_[k]=bins[2*k+1]/mag;}else{phasor_re_[k]=1;phasor_im_[k]=0;}}else switch(k&3){case 1:{float pr=phasor_re_[k];phasor_re_[k]=-phasor_im_[k];phasor_im_[k]=pr;break;}case 2:phasor_re_[k]=-phasor_re_[k];phasor_im_[k]=-phasor_im_[k];break;case 3:{float pr=phasor_re_[k];phasor_re_[k]=phasor_im_[k];phasor_im_[k]=-pr;break;}default:break;}float mag=k<=unsigned(4+p[4]*123)?magnitude_[k]*powf(float(k)/16,tilt):0;int dest=int(float(k)*shift_mult);if(dest>0 && dest<int(N/2)){temp_re_[dest]+=mag*phasor_re_[k];temp_im_[dest]+=mag*phasor_im_[k];}}for(unsigned i=0;i<16;++i){unsigned k=1+i*7;spectrum[i]=sqrtf(temp_re_[k]*temp_re_[k]+temp_im_[k]*temp_im_[k])/N;}frozen_=hold;frame_pending_=true;}
 void spectral_synthesize(){
  float* bins=spectral_bins();float* work=bins+N;
  const float* temp_re_=work+N;const float* temp_im_=temp_re_+N/2;
  bins[0]=bins[1]=0; // DC and Nyquist in PFFFT's ordered real format
  for(unsigned k=1;k<N/2;++k){bins[2*k]=temp_re_[k];bins[2*k+1]=temp_im_[k];}
  fft_->transform(bins,work,PFFFT_BACKWARD);
  const float* w=fft_->window();
  for(unsigned i=0;i<N;++i)ola_[(ola_read_+i)%(N*2)]+=(bins[i]/N)*w[i]/1.5f;
  frame_pending_=false;
 }
public:
 bool ready()const{return fft_->ready();}
 void reset(){auto* plan=fft_;__builtin_memset(static_cast<void*>(this),0,sizeof(*this));fft_=plan;noise_=0x7319ab35;step_frames_=1;blend_=1;folder_.Init();}
 uint8_t lanes[6]{};float second_position=0,position=0,grain=0;float spectrum[16]{};
 void trigger(const CreativeState& c,unsigned kind){if(kind_!=kind){initialized_=false;kind_=kind;}age_=step_age_=0;step_frames_=1;step_=0;noise_=c.seed;phase_=mod_=0;gate_=0;blend_=1,old_speed_=1,speed_=1;for(auto& l:lanes)l=0;ratio_age_=16;decay_age_=64;frame_pending_=false;}
 void trigger_leaf(const CreativeState& c,unsigned kind){initialized_=false;write_=slot_=old_slot_=0;reel_source_=nullptr;read_=old_read_=0;low_=previous_=0;frozen_=false;freeze_mix_=0;fft_write_=ola_read_=0;for(float& x:ola_)x=0;trigger(c,kind);}
 float next(unsigned kind,float hz,float rate,float bpm,const float* p,const CreativeState& c,const WavView* assets,unsigned sample_slot,bool released,float input){
  float x=0;hz=hz<rate*0.4f?hz:rate*0.4f;
  if(kind==unsigned(Instrument::WaveSequence)){ // Sample/Pitch/Timing/Gate/Shape/Mod, with independent loop lengths.
   if(!age_ || step_age_>=step_frames_){if(age_)++step_;step_age_=0;for(unsigned l=0;l<6;++l){lanes[l]=uint8_t(step_%c.length[l]);if(c.mutation && random()%100<c.mutation)lanes[l]=uint8_t(random()%c.length[l]);}old_speed_=speed_;old_read_=read_;old_slot_=slot_;slot_=(sample_slot+c.value[0][lanes[0]])%64;read_=0;blend_=0;step_frames_=uint64_t(rate*60/(bpm*96)*(6+c.value[2][lanes[2]])*(0.5f+p[2]*1.5f));if(!step_frames_)step_frames_=1;}
   unsigned slot=(sample_slot+c.value[0][lanes[0]])%64;WavView s=assets[slot];float exponent=(float(c.value[1][lanes[1]])-48+(p[1]-0.5f)*24)/12;++ratio_age_;if(ratio_age_>=16 || fabsf(exponent-ratio_exp_)>0.004f){ratio_=powf(2,exponent);ratio_exp_=exponent;ratio_age_=0;}float ratio=ratio_;float speed=hz/261.625565f*ratio*((s.data || s.reader)?float(s.rate)/rate:1);phase_=wrap(phase_+hz*ratio/rate,1);float source=(s.data || s.reader)?pcm(s,read_):wave(c.value[0][lanes[0]],phase_);WavView old_view=assets[old_slot_];float old=(old_view.data || old_view.reader)?pcm(old_view,old_read_):previous_;speed_=speed;read_+=speed_;old_read_+=old_speed_;blend_+=1/(1+p[0]*rate*0.08f);if(blend_>1)blend_=1,old_speed_=1,speed_=1;previous_=source;x=old+(source-old)*blend_;float phase=float(step_age_)/step_frames_,duty=float(c.value[3][lanes[3]]+1)/128;float shape=(float(c.value[4][lanes[4]])/127+p[3])*0.5f;float contour=phase<duty?powf(1-phase/duty,0.2f+shape*3):0;float target=contour*(0.4f+float(c.value[5][lanes[5]])/127*p[4]*1.2f);gate_+=(target-gate_)*0.03f;x*=gate_;++step_age_;position=phase;
  }else if(kind==unsigned(Instrument::TapeMicrosound)){ // Two overlapping windowed genes from immutable PCM; bounded internal overdub reel.
   WavView s=assets[sample_slot];if(!initialized_ || reel_source_!=s.data || reel_reader_!=s.reader || reel_rate_!=s.rate || reel_frames_!=s.frames || reel_channels_!=s.channels || reel_bits_!=s.bits || reel_format_!=s.format){reel_source_=s.data;reel_reader_=s.reader;reel_rate_=s.rate;reel_frames_=s.frames;reel_channels_=s.channels;reel_bits_=s.bits;reel_format_=s.format;__builtin_memset(tape_valid_,0,sizeof tape_valid_);tape_hz_=hz;initialized_=true;}
   float speed=(p[0]-0.5f)*4*hz/261.625565f,size=32+floorf(p[1]*1984),start=p[2]*(4096-size);phase_=wrap(phase_+fabsf(speed),size);float a=phase_,b=wrap(a+size*0.5f,size);float pa=start+(speed<0?wrap(size-1-a,size):a),pb=start+(speed<0?wrap(size-1-b,size):b);float wa=0.5f-0.5f*cosf(6.283185307f*a/size),wb=0.5f-0.5f*cosf(6.283185307f*b/size);float va=tape_cell(unsigned(pa)%4096,s,rate),vb=tape_cell(unsigned(pb)%4096,s,rate);x=(va*wa+vb*wb*p[3])/(wa+wb*p[3]+0.001f);if(p[4]>0.001f){reel_[write_]=tanhf(tape_cell(write_,s,rate)*0.995f+input*p[4]*0.5f);tape_valid_[write_/32]|=uint32_t(1)<<(write_%32);write_=(write_+1)%4096;}position=pa/4096;second_position=pb/4096;grain=size/4096;
  }else if(kind==unsigned(Instrument::WestCoast)){ // Phase-modulated complex oscillator -> periodic wavefolder -> LPG.
   phase_=wrap(phase_+hz/rate,1);float ratio=0.25f+floorf(p[2]*31)/4;mod_=wrap(mod_+hz*ratio/rate,1);float source=sinf(phase_*6.283185307f+sinf(mod_*6.283185307f)*p[1]*8);float drive=1+p[0]*7;folder_.SetGain(drive);float folded=folder_.Process(source);if(age_==0){decay_=1;decay_p3_=-2;}++decay_age_;if(decay_age_>=64 || fabsf(p[3]-decay_p3_)>0.01f){decay_=expf(-float(age_)/(rate*(0.015f+p[3]*1.8f)));decay_step_=expf(-1.0f/(rate*(0.015f+p[3]*1.8f)));decay_p3_=p[3];decay_age_=0;}else decay_*=decay_step_;float decay=decay_;gate_+=((released?0:decay)-gate_)*0.01f;float coef=0.003f+gate_*(0.1f+p[4]*0.7f);low_+=(folded-low_)*coef;x=low_*gate_;position=gate_;
  }else if(kind==unsigned(Instrument::SpectralFreeze)){ // 256-point STFT; source PCM (or built-in harmonic source), hop64, Hann OLA.
   WavView s=assets[sample_slot];phase_=wrap(phase_+hz/rate,1);float source=(s.data || s.reader)?pcm(s,float(age_)*hz/261.625565f*s.rate/rate):sinf(6.283185307f*phase_)+0.3f*sinf(6.283185307f*phase_*3);reel_[fft_write_]=source;fft_write_=(fft_write_+1)%N;if(age_%64==0 && age_>=N)spectral_analyze(p);else if(age_%64==32 && frame_pending_)spectral_synthesize();float wet=ola_[ola_read_];ola_[ola_read_]=0;ola_read_=(ola_read_+1)%(N*2);freeze_mix_+=(p[3]-freeze_mix_)*0.005f;x=source*(1-freeze_mix_)+wet*freeze_mix_;position=frozen_?1:0;
  }
  ++age_;return tanhf(x)*0.16f;
 }
};
}
