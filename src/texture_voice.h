#pragma once
#include "texture_pcm.h"
#include "render_bundle_slot.h"
#include <string.h>
namespace groove {
class TextureVoice {
public:
 // Set once at engine creation. The second half only depends on the
 // previous native block. Spread its work across samples 2..17 while the
 // first half plays, leaving at least eight samples for upsampling.
 void assign_track(unsigned track){finish_at_=2+(track&15);}
 bool ready()const{return dsp_.ready();}
 void init(uint32_t seed){dsp_.init(seed);reset_converter();}
 bool stage_layout(unsigned mode,unsigned quality){return dsp_.stage_layout(mode,quality);}
 void accept_layout(uint32_t seed){dsp_.accept_layout(seed);reset_converter();}
 // Logical reset is constant-time. Old buffers cannot be read before the next
 // audio-owner use has performed the same seeded init as an eager reset.
 void reset(uint32_t seed){retire_fir();seed_=seed;pending_=true;position_=0;strum_=false;}
 void reseed(uint32_t seed){if(pending_)seed_=seed;else dsp_.reseed(seed);}
 void trigger(){prepare();strum_=true;}
 bool boundary()const{return position_==0;}
 bool frozen()const{return !pending_ && dsp_.frozen();}
 void next(const float* parameters,float in_l,float in_r,float& l,float& r,
           RenderBundleSlot* helper=nullptr,uint64_t sample_clock=0){
  prepare();
  const unsigned sample=position_%24;
  if(!sample && output_window_){
   if(!up_job_.take(output_,24))TextureFirWork::Up::render(output_window_,16,output_);
   output_window_=nullptr;
  }
  l=output_[sample].l;
  r=output_[sample].r;
  input_[sample]={in_l,in_r};
  ++position_;
  // Output 15 of the 2:3 FIR reads at most input floor(15*3/2) = 22.
  // The final input belongs to the next history window. Publish this half
  // one sample early and append the real final input at the block boundary.
  if(position_==47){
   if(down_job_.job){
    down_job_.take(native_,16);
    encode_texture_pcm(native_,short_in_);
   }
   const auto* first=down_.append(input_,23);
   if(auto* job=down_job_.claim(helper)){
    job->fir.capture_down<23>(first);
    down_job_.publish(sample_clock+1);
   }else{
    TextureFirWork::Down::render(first,24,native_);
    encode_texture_pcm(native_,short_in_+16);
   }
  }
  if(position_==finish_at_){
   dsp_.finish(short_out_);
   stage_output(16,helper,sample_clock+25-position_);
  }
  if(position_%24)return;

  if(position_==24){
   const auto* first=down_.append(input_,24);
   if(auto* job=down_job_.claim(helper)){
    job->fir.capture_down(first);
    down_job_.publish(sample_clock+24);
   }else{
    TextureFirWork::Down::render(first,24,native_);
    encode_texture_pcm(native_,short_in_);
   }
  }else{
   down_.append(input_+23,1);
   if(down_job_.job){
    down_job_.take(native_,16);
    encode_texture_pcm(native_,short_in_+16);
   }
   dsp_.process(parameters,short_in_,short_out_,strum_,true);
   strum_=false;
   position_=0;
   stage_output(0,helper,sample_clock+1);
  }
 }
private:
 struct FirJob {
  RenderBundleJob* job=nullptr;
  RenderBundleSlot* owner=nullptr;
  RenderBundleJob* claim(RenderBundleSlot* helper){
   owner=helper;
   job=helper?helper->claim():nullptr;
   return job;
  }
  void publish(uint64_t deadline){job->start_sample=deadline;owner->publish(*job);}
  bool take(TextureStereo* output,unsigned frames){
   if(!job)return false;
   const bool ready=owner->progress(*job)!=0;
   if(ready)memcpy(output,job->fir.output,frames*sizeof(*output));
   else job->fir.render_to(output);
   owner->note_fir(ready,job->fir.direction);
   retire();
   return true;
  }
  void retire(){if(job){owner->retire(*job);job=nullptr;}}
 };
 void stage_output(unsigned offset,RenderBundleSlot* helper,uint64_t deadline){
  decode_texture_pcm(short_out_+offset,native_);
  output_window_=up_.append(native_,16);
  if(auto* job=up_job_.claim(helper)){
   job->fir.capture_up(output_window_);
   up_job_.publish(deadline);
  }
 }
 void retire_fir(){up_job_.retire();down_job_.retire();output_window_=nullptr;}
 FirJob down_job_,up_job_;
 const TextureStereo* output_window_=nullptr;
 void reset_converter(){retire_fir();down_.reset();up_.reset();position_=0;strum_=false;for(auto& f:output_)f={};for(auto& f:short_out_)f={};pending_=false;}
 void prepare(){if(pending_)init(seed_);}
 TextureDsp dsp_;TextureRateConverter<2,3> down_;TextureRateConverter<3,2> up_;
 TextureStereo input_[24]{},output_[24]{},native_[16]{};TextureFrame short_in_[32]{},short_out_[32]{};
 unsigned position_=0,finish_at_=24;bool strum_=false,pending_=false;uint32_t seed_=1;
};
}
