#pragma once
#include "texture_dsp.h"
#include "texture_fir.h"
#include <math.h>

namespace groove {
static_assert(sizeof(TextureStereo)==2*sizeof(float) && sizeof(TextureFrame)==2*sizeof(int16_t));

// One native half-block. Each frame is an interleaved left/right pair.
inline void encode_texture_pcm(const TextureStereo* input,TextureFrame* output){
#if defined(__aarch64__)
 auto convert=[](float32x4_t values) __attribute__((always_inline)){
  const auto magnitude=vandq_u32(vreinterpretq_u32_f32(values),vdupq_n_u32(0x7fffffffu));
  const auto finite=vcltq_u32(magnitude,vdupq_n_u32(0x7f800000u));
  values=vbslq_f32(finite,values,vdupq_n_f32(0));
  // FCVTAS rounds half away from zero. Clip before scaling even very large
  // finite samples, then saturate +32768 to the positive int16 endpoint.
  values=vmaxq_f32(vdupq_n_f32(-1),vminq_f32(values,vdupq_n_f32(1)));
  return vqmovn_s32(vcvtaq_s32_f32(vmulq_n_f32(values,32768)));
 };
 for(unsigned i=0;i<16;i+=4){
  float32x4_t a,b;
  __builtin_memcpy(&a,input+i,sizeof a);
  __builtin_memcpy(&b,input+i+2,sizeof b);
  const int16x8_t packed=vcombine_s16(convert(a),convert(b));
  __builtin_memcpy(output+i,&packed,sizeof packed);
 }
#else
 auto convert=[](float value)->int16_t{
  if(!isfinite(value))return 0;
  return int16_t(fmaxf(-32768,fminf(32767,roundf(value*32768))));
 };
 for(unsigned i=0;i<16;++i)output[i]={convert(input[i].l),convert(input[i].r)};
#endif
}

inline void decode_texture_pcm(const TextureFrame* input,TextureStereo* output){
#if defined(__aarch64__)
 for(unsigned i=0;i<16;i+=4){
  int16x8_t packed;
  __builtin_memcpy(&packed,input+i,sizeof packed);
  const auto a=vcvtq_n_f32_s32(vmovl_s16(vget_low_s16(packed)),15);
  const auto b=vcvtq_n_f32_s32(vmovl_s16(vget_high_s16(packed)),15);
  __builtin_memcpy(static_cast<void*>(output+i),&a,sizeof a);
  __builtin_memcpy(static_cast<void*>(output+i+2),&b,sizeof b);
 }
#else
 for(unsigned i=0;i<16;++i)output[i]={input[i].l/32768.f,input[i].r/32768.f};
#endif
}
}
