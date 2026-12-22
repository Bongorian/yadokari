#pragma once
#include "texture_pcm.h"
#include "render_bundle_slot.h"
#include <string.h>
namespace groove {
struct TextureFirJob {
 RenderBundleJob* job=nullptr;
 RenderBundleSlot* owner=nullptr;
 RenderBundleJob* claim(RenderBundleSlot* helper){
  owner=helper;
  job=helper?helper->claim():nullptr;
  return job;
 }
 void publish(uint64_t deadline){job->start_sample=deadline;owner->publish(*job);}
 template<unsigned available>
 bool submit_input(RenderBundleSlot* helper,const TextureStereo* first,uint64_t clock){
  if(!claim(helper))return false;
  job->fir.capture_down<available>(first);
  // The first half is consumed at position 47, the second at 48.
  publish(clock+(available==23?1:23));
  return true;
 }
 bool take_output(TextureStereo (&output)[24]){
  if(!job)return false;
  const bool ready=owner->progress(*job)!=0;
  if(ready)memcpy(output,job->fir.output,sizeof output);
  else job->fir.render_to(output);
  owner->note_fir(ready,job->fir.direction);
  retire();
  return true;
 }
 bool take_input(TextureStereo* scratch,TextureFrame* result){
  if(!job)return false;
  const bool ready=owner->progress(*job)!=0;
  // Never touch a worker's output until the release publication.
  if(ready)memcpy(result,job->input_pcm,sizeof job->input_pcm);
  else{
   job->fir.render_to(scratch);
   encode_texture_pcm(scratch,result);
  }
  owner->note_fir(ready,job->fir.direction);
  retire();
  return true;
 }
 void retire(){if(job){owner->retire(*job);job=nullptr;}}
};

// Only the audio owner touches these entries. Workers see an immutable FIR
// snapshot and write only their own result. A slot collision is a cache miss.
class TextureInputs {
 friend class TextureVoice;
 struct Entry {
  TextureFirJob work;
  TextureStereo local[TextureFirWork::Down::kHistory+24];
  TextureFrame pcm[16];
  uint64_t clock=0;
  unsigned users=0,frames=0;
  // Circle compares one byte at a time. Compare the common (equal)
  // case in parallel, without floating point equality or hash collisions.
  template<unsigned bytes>
  static bool matches(const TextureStereo* a,const TextureStereo* b){
#if defined(__aarch64__)
   const auto* x=reinterpret_cast<const unsigned char*>(a);
   const auto* y=reinterpret_cast<const unsigned char*>(b);
   uint8x16_t diff=vdupq_n_u8(0);
   for(unsigned i=0;i+16<=bytes;i+=16)
    diff=vorrq_u8(diff,veorq_u8(vld1q_u8(x+i),vld1q_u8(y+i)));
   if(vmaxvq_u8(diff))return false;
   constexpr unsigned tail=bytes%16;
   if constexpr(tail)return !__builtin_memcmp(x+bytes-tail,y+bytes-tail,tail);
   return true;
#else
   return !memcmp(a,b,bytes);
#endif
  }
  template<unsigned available>
  bool acquire(const TextureStereo* first,RenderBundleSlot* helper,uint64_t now){
   constexpr unsigned history=TextureFirWork::Down::kHistory;
   constexpr unsigned bytes=(history+available)*sizeof(TextureStereo);
   if(users){
    if(clock!=now || frames!=available)return false;
    const auto* window=work.job?work.job->fir.window:local;
    if(!matches<bytes>(window,first-history))return false;
   }else{
    clock=now;
    frames=available;
    if(!work.submit_input<available>(helper,first,now)){
     memcpy(local,first-history,bytes);
     TextureStereo native[16];
     TextureFirWork::Down::render(first,24,native);
     encode_texture_pcm(native,pcm);
    }
   }
   ++users;
   return true;
  }
  void release(){if(!--users)work.retire();}
  void take(TextureStereo* native,TextureFrame* result){
   if(work.take_input(native,pcm)){
    // No further readers can join this window after consumption begins.
    frames=0;
   }
   memcpy(result,pcm,sizeof pcm);
   release();
  }
 };
 // At position 47 the next half starts while later tracks still read the first.
 Entry entries_[2][8];
};

class TextureVoice {
public:
 // Set once at engine creation. The second half only depends on the
 // previous native block. Spread its work across samples 2..17 while the
 // first half plays, leaving at least eight samples for upsampling.
 void assign_track(unsigned track){finish_at_=2+(track&15);}
 bool ready()const{return dsp_.ready();}
 void init(uint32_t seed){dsp_.init(seed);reset_converter();}
 bool stage_layout(unsigned mode,unsigned quality){return dsp_.stage_layout(mode,quality);}
 void accept_layout(uint32_t seed,unsigned cohort=0){
  dsp_.accept_layout(seed);
  reset_converter();
  // Split each 24-frame USB period twice, keeping paired voices in
  // opposite halves. Multiples of three preserve the 2:3 FIR phase.
  // Prefix both conversion stages with silence, never delay real input.
  initial_offset_=24*(cohort&1)+12*((cohort>>1)&1);
  if(initial_offset_>=24)for(unsigned i=0;i<16;++i)short_in_[i]={};
  for(unsigned i=0;i<initial_offset_%24;++i)input_[i]={};
 }
 // Logical reset is constant-time. Old buffers cannot be read before the next
 // audio-owner use has performed the same seeded init as an eager reset.
 void reset(uint32_t seed){retire_fir();seed_=seed;pending_=true;position_=0;strum_=false;}
 void reseed(uint32_t seed){if(pending_)seed_=seed;else dsp_.reseed(seed);}
 void trigger(){prepare();strum_=true;}
 bool boundary()const{return position_==0;}
 // Only copy audio between the half-block, FIR and processor boundaries.
 // All other samples must pass through next(), including initial offsets.
 bool exchange_cached(const TextureStereo& input,float& left,float& right){
  const unsigned pos=position_;
  if(pos==0 || pos==23 || pos==24 || pos>=46 || pos+1==finish_at_)return false;
  const unsigned index=pos<24?pos:pos-24;
  left=output_[index].l;
  right=output_[index].r;
  input_[index]=input;
  position_=pos+1;
  return true;
 }
 bool frozen()const{return !pending_ && dsp_.frozen();}
 void next(const float* parameters,float in_l,float in_r,float& l,float& r,
           RenderBundleSlot* helper=nullptr,uint64_t sample_clock=0,TextureInputs* inputs=nullptr,unsigned source=0){
  prepare();
  // Keep boundary() true until the first parameter and admission pass.
  if(initial_offset_){position_=initial_offset_;initial_offset_=0;}
  const unsigned sample=position_%24;
  if(!sample && output_window_){
   if(silent_frames_==kSilentWindow){
    for(auto& frame:output_)frame={};
   }else if(!up_job_.take_output(output_))TextureFirWork::Up::render(output_window_,16,output_);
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
   consume_input(short_in_);
   stage_input<23>(helper,sample_clock,inputs,source,short_in_+16);
  }
  if(position_==finish_at_){
   dsp_.finish(short_out_);
   stage_output(16,helper,sample_clock+25-position_);
  }
  if(position_%24)return;

  if(position_==24){
   stage_input<24>(helper,sample_clock,inputs,source,short_in_);
  }else{
   down_.append(input_+23,1);
   consume_input(short_in_+16);
   dsp_.process(parameters,short_in_,short_out_,strum_,true);
   strum_=false;
   position_=0;
   stage_output(0,helper,sample_clock+1);
  }
 }
private:
 template<unsigned available>
 void stage_input(RenderBundleSlot* helper,uint64_t clock,TextureInputs* inputs,unsigned source,TextureFrame* result){
  const auto* first=down_.append(input_,available);
  if(inputs){
   auto& entry=inputs->entries_[available==23][source&7];
   if(entry.acquire<available>(first,helper,clock)){shared_=&entry;return;}
  }
  if(!down_job_.submit_input<available>(helper,first,clock)){
   TextureFirWork::Down::render(first,24,native_);
   encode_texture_pcm(native_,result);
  }
 }
 void consume_input(TextureFrame* result){
  if(shared_){shared_->take(native_,result);shared_=nullptr;}
  else down_job_.take_input(native_,result);
 }
 // Count only completely zero PCM halves. The history is still appended
 // in real time, including during silence, so the next attack sees the
 // same prefix as the unconditionally rendered FIR.
 static constexpr unsigned kSilentWindow=TextureFirWork::Up::kHistory+16;
 static_assert(kSilentWindow%16==0);
 unsigned silent_frames_=0;
 void stage_output(unsigned offset,RenderBundleSlot* helper,uint64_t deadline){
  decode_texture_pcm(short_out_+offset,native_);
  output_window_=up_.append(native_,16);
  uint64_t words[sizeof(TextureFrame)*16/sizeof(uint64_t)];
  memcpy(words,short_out_+offset,sizeof words);
  uint64_t bits=0;
  for(auto word:words)bits|=word;
  if(bits)silent_frames_=0;
  else if(silent_frames_<kSilentWindow)silent_frames_+=16;
  if(silent_frames_==kSilentWindow)return;
  if(auto* job=up_job_.claim(helper)){
   job->fir.capture_up(output_window_);
   up_job_.publish(deadline);
  }
 }
 void retire_fir(){if(shared_){shared_->release();shared_=nullptr;}up_job_.retire();down_job_.retire();output_window_=nullptr;}
 TextureInputs::Entry* shared_=nullptr;
 TextureFirJob down_job_,up_job_;
 const TextureStereo* output_window_=nullptr;
 unsigned initial_offset_=0;
 void reset_converter(){initial_offset_=0;retire_fir();silent_frames_=0;down_.reset();up_.reset();position_=0;strum_=false;for(auto& f:output_)f={};for(auto& f:short_out_)f={};pending_=false;}
 void prepare(){if(pending_)init(seed_);}
 TextureDsp dsp_;TextureRateConverter<2,3> down_;TextureRateConverter<3,2> up_;
 TextureStereo input_[24]{},output_[24]{},native_[16]{};TextureFrame short_in_[32]{},short_out_[32]{};
 unsigned position_=0,finish_at_=24;bool strum_=false,pending_=false;uint32_t seed_=1;
};
}
