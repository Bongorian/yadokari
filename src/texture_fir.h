#pragma once
#include "texture_rate_coefficients.h"
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace groove {
struct TextureStereo {float l=0,r=0;};
// Fixed polyphase FIR. No dynamic allocation or coefficient generation in audio.
template<unsigned L,unsigned M> class TextureRateConverter {
public:
 void reset(){
  // The first append starts at zero and reads its prefix from the end of
  // the lower ring. Every other history sample is overwritten before use.
  head_=255;
  for(unsigned i=256-kHistory;i<256;++i)history_[i]={};
 }
 // Called with the fixed 48/32-frame quanta (multiples of M).
 void block(const TextureStereo* input,unsigned count,TextureStereo* output){
  render(append(input,count),count,output);
 }
 // The mirrored ring exposes a contiguous FIR window including old taps.
 // The oldest samples remain valid until the next append wraps the ring.
 const TextureStereo* append(const TextureStereo* input,unsigned count){
  unsigned first=(head_+1)&255;
  // Two contiguous spans at most, even when crossing the ring boundary.
  unsigned at=first;
  while(count){
   const unsigned span=count<256-at?count:256-at;
   for(unsigned i=0;i<span;++i)history_[at+i]=history_[at+256+i]=input[i];
   head_=at+span-1;
   at=0;input+=span;count-=span;
  }
  if(first<kHistory)first+=256;
  return history_+first;
 }
 static constexpr unsigned kTaps=sizeof kTextureRateFilter/sizeof *kTextureRateFilter;
 static constexpr unsigned kHistory=(kTaps-1)/L;
 static void render(const TextureStereo* first,unsigned count,TextureStereo* output){
  unsigned out=0,total=count*L/M;
#if defined(__aarch64__)
  for(unsigned offset=0;count-offset>=8*M;offset+=8*M){
   render_eight_groups(first+offset,output+out);
   out+=8*L;
  }
#endif
  for(;out<total;++out){unsigned phase=out*M%L;const TextureStereo* recent=first+out*M/L;TextureStereo value{};
   for(unsigned k=0;k<coefficients_.count[phase];++k){float coefficient=coefficients_.value[phase][k];const auto& in=recent[-int(k)];value.l+=in.l*coefficient;value.r+=in.r*coefficient;}
   output[out]=value;
  }
 }
private:
#if defined(__aarch64__)
 // Pack a USB half-block by input phase. Consecutive stereo frames in a
 // row feed successive outputs of one polyphase branch, so one coefficient
 // serves eight outputs without a gather or a change in tap order.
 static void render_eight_groups(const TextureStereo* first,TextureStereo* output){
  constexpr unsigned prefix=(kHistory+M-1)/M;
  float rows[M][2*(prefix+8)];
  for(unsigned g=0;g<prefix+8;++g)for(unsigned r=0;r<M;++r){
   const int offset=(int(g)-int(prefix))*int(M)+int(r);
   if(offset>=-int(kHistory)){
    rows[r][2*g]=first[offset].l;
    rows[r][2*g+1]=first[offset].r;
   }
  }
  // Keep the branches independent so the CPU can issue several MACs
  // while the previous tap is pending. Each sum still visits taps in order.
  float32x4_t sums[L][4]={};
  auto accumulate=[&](unsigned n,unsigned residue,unsigned group) __attribute__((always_inline)){
   const unsigned phase=n*M%L,advance=n*M/L;
   const float* samples=rows[(advance+M-residue)%M]+2*(prefix-group-(advance<residue));
   const float weight=coefficients_.value[phase][group*M+residue];
   for(unsigned v=0;v<4;++v)sums[n][v]=vfmaq_n_f32(sums[n][v],vld1q_f32(samples+v*4),weight);
  };
  constexpr unsigned groups=kTaps/(L*M);
  for(unsigned g=0;g<groups;++g)
   for(unsigned residue=0;residue<M;++residue)
    for(unsigned n=0;n<L;++n)accumulate(n,residue,g);
  for(unsigned n=0;n<L;++n){
   for(unsigned r=0;groups*M+r<coefficients_.count[n*M%L];++r)accumulate(n,r,groups);
   for(unsigned v=0;v<4;++v){
    vst1_f32(&output[(v*2)*L+n].l,vget_low_f32(sums[n][v]));
    vst1_f32(&output[(v*2+1)*L+n].l,vget_high_f32(sums[n][v]));
   }
  }
 }
#endif
 struct Coefficients {
  float value[L][(kTaps+L-1)/L]{};
  unsigned count[L]{};
  constexpr Coefficients(){
   for(unsigned phase=0;phase<L;++phase)for(unsigned k=0;phase+k*L<kTaps;++k){
    value[phase][k]=kTextureRateFilter[phase+k*L]*L;
    ++count[phase];
   }
  }
 };
 inline static constexpr Coefficients coefficients_{};
 TextureStereo history_[512]{};unsigned head_=0;
};

// A job contains its own input history. The worker never borrows the live ring.
struct TextureFirWork {
 using Down=TextureRateConverter<2,3>;
 using Up=TextureRateConverter<3,2>;
 enum class Direction : unsigned char {None,Downsample,EarlyDownsample,Upsample};
 Direction direction=Direction::None;
 TextureStereo window[Down::kHistory+24],output[24];
 static_assert(Up::kHistory+16<=Down::kHistory+24);
 template<unsigned available=24> void capture_down(const TextureStereo* first){
  static_assert(available==23 || available==24);
  direction=available==23?Direction::EarlyDownsample:Direction::Downsample;
  // The SIMD packing reads a complete row. Its last entry never feeds a
  // tap in this half, and is initialized even before that input exists.
  __builtin_memcpy(window,first-Down::kHistory,(Down::kHistory+available)*sizeof(TextureStereo));
  if constexpr(available==23)window[Down::kHistory+23]={};
 }
 void capture_up(const TextureStereo* first){
  direction=Direction::Upsample;
  __builtin_memcpy(window,first-Up::kHistory,(Up::kHistory+16)*sizeof(TextureStereo));
 }
 void render_to(TextureStereo* result)const{
  if(direction==Direction::Upsample)Up::render(window+Up::kHistory,16,result);
  else Down::render(window+Down::kHistory,24,result);
 }
};
}
