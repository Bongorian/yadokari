#include "texture_pcm.h"
#include <limits>
#include <cassert>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <chrono>
using groove::TextureStereo;
// Pre-optimization boundary converter, kept independent for exact regression.
// Build with production -O2: AArch64 contracts scalar MACs just as Circle does.
template<unsigned L,unsigned M> struct Original {
 TextureStereo history[128]{};unsigned head=0;
 void block(const TextureStereo* input,unsigned count,TextureStereo* output){unsigned out=0;for(unsigned i=0;i<count;++i){head=(head+1)&127;history[head]=input[i];while(out*M/L==i){unsigned phase=out*M%L;TextureStereo v{};for(unsigned k=0;phase+k*L<193;++k){float c=groove::kTextureRateFilter[phase+k*L]*L;const auto& s=history[(head-k)&127];v.l+=s.l*c;v.r+=s.r*c;}output[out++]=v;}}}
};
template<unsigned L,unsigned M,unsigned Count> void check(bool benchmark){
 Original<L,M> original;groove::TextureRateConverter<L,M> optimized;TextureStereo input[Count],a[Count*L/M],b[Count*L/M];unsigned rng=7;float error=0;
 for(unsigned block=0;block<4096;++block){for(auto& s:input){rng=1664525*rng+1013904223;s.l=float(int(rng>>8)-8388608)/8388608;rng=1664525*rng+1013904223;s.r=float(int(rng>>8)-8388608)/8388608;}original.block(input,Count,a);optimized.block(input,Count,b);assert(std::memcmp(a,b,sizeof a)==0);for(unsigned i=0;i<Count*L/M;++i)error=fmaxf(error,fmaxf(fabsf(a[i].l-b[i].l),fabsf(a[i].r-b[i].r)));}
 std::printf("FIR %u:%u input %u, PCM byte equal, max error %.9g\n",L,M,Count,error);assert(error==0);
 optimized.reset();Original<L,M> reset;reset.block(input,Count,a);optimized.block(input,Count,b);for(unsigned i=0;i<Count*L/M;++i)assert(a[i].l==b[i].l && a[i].r==b[i].r);
 if(!benchmark)return;
 volatile float sink=0;auto bench=[&](auto& converter){auto start=std::chrono::steady_clock::now();for(unsigned i=0;i<32768;++i){converter.block(input,Count,a);sink=a[i%(Count*L/M)].l;}return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();};
 double before=bench(original),after=bench(optimized);std::printf("FIR %u:%u original %.3fs optimized %.3fs ratio %.3f sink %.3f\n",L,M,before,after,after/before,float(sink));

}
static void check_pcm(){
 using groove::TextureFrame;
 TextureStereo input[16],decoded[16];
 TextureFrame pcm[16];
 auto scalar=[](float v)->int16_t{
  if(!std::isfinite(v))return 0;
  return int16_t(std::fmax(-32768.f,std::fmin(32767.f,std::round(v*32768.f))));
 };
 auto check=[&]{
  groove::encode_texture_pcm(input,pcm);
  groove::decode_texture_pcm(pcm,decoded);
  for(unsigned i=0;i<16;++i){
   assert(pcm[i].l==scalar(input[i].l) && pcm[i].r==scalar(input[i].r));
   assert(decoded[i].l==pcm[i].l/32768.f && decoded[i].r==pcm[i].r/32768.f);
  }
 };
 // Every int16 code, its half-step, and the adjacent representable floats.
 for(int first=-32768;first<32768;first+=16){
  for(int i=0;i<16;++i){
   const float base=float(first+i)/32768;
   input[i]={base,base+.5f/32768};
  }
  check();
  for(auto& x:input){float tie=x.r;x={std::nextafter(tie,-INFINITY),std::nextafter(tie,INFINITY)};}
  check();
 }
 const float values[]={0.f,-0.f,1.f,-1.f,2.f,-2.f,INFINITY,-INFINITY,NAN,-NAN,
     std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),
     std::numeric_limits<float>::denorm_min(),-std::numeric_limits<float>::denorm_min(),.125f,-.375f};
 for(unsigned i=0;i<16;++i)input[i]={values[i],values[15-i]};
 check();
 std::puts("PCM conversion: every int16 code and half-step, adjacent floats, nonfinite and saturation passed");
}
int main(int argc,char**){check_pcm();check<2,3,48>(argc>1);check<3,2,32>(argc>1);check<2,3,24>(argc>1);check<3,2,16>(argc>1);check<2,3,27>(false);check<3,2,18>(false);}
