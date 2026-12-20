// Maximum native controls and subsequent reset must remain memory-safe.
#include "texture_dsp.h"
#include <cstring>
#include "clouds/dsp/correlator.h"
#include "clouds/dsp/grain.h"
#include "clouds/dsp/wsola_sample_player.h"
#include "clouds/dsp/pvoc/frame_transformation.h"
#include "clouds/dsp/parameters.h"
#include "stmlib/utils/random.h"
#include <vector>
#include <thread>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
// A reseed, mode change or second channel between FFT stages must observe
// exactly the stream position the original, single-call hop left behind.
static void check_spectral_random_schedule(){
 constexpr unsigned size=4096,textures=5;
 std::vector<float> memory(textures*size/2),bins(size),work(size);
 clouds::FrameTransformation modifier;
 clouds::RandomStream stream{};
 modifier.Init(memory.data(),size,textures,stream);
 clouds::Parameters p{};p.position=.43f;p.pitch=3;p.spectral.warp=.5f;p.spectral.quantization=.8f;
 for(unsigned i=0;i<128;++i){
  p.freeze=(i&1)!=0;p.gate=i%3!=0;
  p.spectral.refresh_rate=(i&2)?.27f:.81f;
  for(unsigned n=0;n<size;++n)bins[n]=float(int(n%83)-41)*.17f;
  const uint32_t seed=151u+i*123091u;
  stream.state=seed;
  assert(modifier.ReserveRandom(p)==seed);
  const auto expected=stream.state;
  modifier.UseFrameSeed(seed);
  modifier.Process(p,bins.data(),work.data());
  assert(modifier.FrameRandomState()==expected);
 }
}
// A WSOLA window may consume the partial result before a search finishes.
static void check_stretch_search(){
 uint32_t random=1;
 for(unsigned size:{1u,31u,32u,48u,64u,129u,511u,2048u}){
  std::vector<uint32_t> source(1+size/32),target(2+size/16);
  for(unsigned pattern=0;pattern<8;++pattern){
   for(auto* data:{&source,&target})for(auto& word:*data){
    random=1664525u*random+1013904223u;
    word=pattern==0?0:pattern==1?0x55555555u:random;
    if(data==&source && pattern>=3)word=(pattern&1)?0:UINT32_MAX;
    if(data==&target && pattern>=5)word=pattern==5?UINT32_MAX:pattern==6?0:random&0x01010101u;
   }
   clouds::Correlator serial,batched;
   for(auto* search:{&serial,&batched}){
    search->Init(source.data(),target.data());
    search->EvaluateSomeCandidates();
    search->StartSearch(size,pattern&1?-197:197,81713);
   }
   while(!serial.done()){
    for(unsigned n=0;n<(size>>2)+16 && !serial.done();++n)serial.EvaluateNextCandidate();
    batched.EvaluateSomeCandidates();
    assert(serial.done()==batched.done() && serial.candidate()==batched.candidate());
    assert(serial.best_match()==batched.best_match());
   }
  }
 }
}

// Compare the integer fast path and its fractional neighbours against the
// interpolating reader, including the mirrored ring tail and a grain ending
// midway through a callback. A power-of-two width reaches the LUT endpoint.
template<clouds::Resolution resolution, clouds::GrainQuality quality, int channels>
static void check_grain() {
 constexpr int ring = 127, width = 64, start = ring - 9, delay = 35;
 clouds::AudioBuffer<resolution> buffers[channels];
 int16_t memory[channels][ring + kInterpolationTail]{}, tails[channels][kCrossFadeSize]{};
 for(int ch = 0; ch < channels; ++ch) {
  buffers[ch].Init(memory[ch],ring + kInterpolationTail,tails[ch]);
  for(int i = 0; i < ring; ++i)
   buffers[ch].Write(float((i * 97 + ch * 41) % 199 - 99) / 103);
 }
 for(int pitch : {65535,65536,65537}) {
  clouds::Grain grain;
  grain.Init();
  grain.Start(delay,ring,start,width,pitch,1.f,.31f,.82f,quality);
  for(int block = 0; block < 5; ++block) {
   float mix[64]{}, envelope[32]{};
   grain.template OverlapAdd<channels,quality>(buffers,mix,envelope,32);
   for(int i = 0; i < 32; ++i) {
    const int n = block * 32 + i - delay;
    float left = 0, right = 0;
    if(n >= 0 && n < width - 1) {
     const float phase = n * (2.f / width);
     float gain = phase >= 1 ? 2.f - phase : phase;
     if(quality == clouds::GRAIN_QUALITY_HIGH) {
      const float window = clouds::lut_window[int(gain * 4096)];
      gain += window - gain;
     }
     auto read = [&](int ch) {
      return gain * buffers[ch].template Read<clouds::InterpolationMethod(quality)>(
          start + ((n * pitch) >> 16), (n * pitch) & 65535);
     };
     const float l = read(0);
     if(channels == 2) {
      const float r = read(1);
      left = l * .31f + r * (1.f - .82f);
      right = r * .82f + l * (1.f - .31f);
     } else { left = l * .31f; right = l * .82f; }
    }
    assert(mix[2*i] == left && mix[2*i+1] == right);
   }
   assert(grain.active() == (32 * (block+1) < delay + width));
  }
 }
}

// Compare four-wide runs to one-sample calls on a nonempty stereo mix.
// Vary the wrap, pre-delay, envelope shape and final partial vector.
template<clouds::GrainQuality quality> static void check_mono_accumulation() {
 constexpr int ring=16411;
 clouds::AudioBuffer<clouds::RESOLUTION_16_BIT> buffer;
 int16_t memory[ring+kInterpolationTail]{},tail[kCrossFadeSize]{};
 buffer.Init(memory,ring+kInterpolationTail,tail);
 for(int i=0;i<ring;++i)buffer.Write(float((i*47)%113-56)/57);
 for(int offset=1;offset<=16;++offset)
 for(int width:{49+offset,64,128,381,1024,16384})
 for(float shape:{.0f,.37f,.5f,.85f}){
  clouds::Grain batch,scalar;
  for(auto* grain:{&batch,&scalar}){
   grain->Init();
   grain->Start(offset%5,ring,ring-offset,width,65536,
              shape,.31f,.82f,quality);
  }
  for(int block=0;block<width/16+3;++block){
   float actual[32],expected[32],envelope[16];
   for(int i=0;i<32;++i)actual[i]=expected[i]=float(i-13)/37;
   batch.OverlapAdd<1,quality>(&buffer,actual,envelope,16);
   for(int i=0;i<16;++i)
    scalar.OverlapAdd<1,quality>(&buffer,expected+2*i,envelope,1);
   assert(!std::memcmp(actual,expected,sizeof actual));
   assert(batch.active()==scalar.active());
  }
 }
}

template<clouds::Resolution resolution> static void check_grain_resolution() {
 check_grain<resolution,clouds::GRAIN_QUALITY_LOW,1>();
 check_grain<resolution,clouds::GRAIN_QUALITY_LOW,2>();
 check_grain<resolution,clouds::GRAIN_QUALITY_MEDIUM,1>();
 check_grain<resolution,clouds::GRAIN_QUALITY_MEDIUM,2>();
 check_grain<resolution,clouds::GRAIN_QUALITY_HIGH,1>();
 check_grain<resolution,clouds::GRAIN_QUALITY_HIGH,2>();
}

// The oracle always interpolates and adds the channels, including the
// mirrored neighbour. Check independent word ranges against the same phase.
template<clouds::Resolution resolution, int channels>
static void check_stretch_signs() {
 constexpr int ring=607;
 clouds::AudioBuffer<resolution> buffer[channels];
 int16_t memory[channels][ring+kInterpolationTail]{},tail[channels][kCrossFadeSize]{};
 unsigned random=33;
 for(unsigned signal=0;signal<7;++signal) {
  for(int ch=0;ch<channels;++ch) {
   buffer[ch].Init(memory[ch],ring+kInterpolationTail,tail[ch]);
   for(int i=0;i<ring;++i) {
    random=random*1664525u+1013904223u;
    float x=float(int(random>>16)-32768)/32768.f;
    if(signal==0)x=0;
    if(signal==1)x=.02f;
    if(signal==2)x=-.02f;
    if(signal==3)x=i<510?0:.27f;
    if(signal==4)x=(ch?-.5f:.5f);
    if(signal==5)x=i%31==0?-.3f:.001f;
    buffer[ch].Write(x);
   }
  }
  for(int increment:{81920,111733,163840,301499})
   for(int start:{0,61,ring-1,-57})for(int samples:{1,31,32,33,77,113}) {
    uint32_t expected[4]{},actual[5]={0,0,0,0,0x91328u};
    for(int n=0;n<samples;++n) {
     const int phase=n*increment, index=(start<0?start+ring:start)+(phase>>16);
     float x=buffer[0].ReadLinear(index,uint16_t(phase));
     if(channels==2)x+=buffer[1].ReadLinear(index,uint16_t(phase));
     expected[n/32]|=uint32_t(x>0.f)<<(31-(n&31));
    }
    const int split=samples>=64?32:0;
    clouds::WSOLASamplePlayer::PackSigns<channels>(buffer,increment,start,0,split,actual);
    clouds::WSOLASamplePlayer::PackSigns<channels>(buffer,increment,start,split,samples,actual+split/32);
    assert(!std::memcmp(expected,actual,sizeof expected) && actual[4]==0x91328u);
   }
 }
}

static void check_prepared_layouts(){
 groove::TextureDsp original,prepared;
 groove::TextureFrame input[32],reference[32],actual[32];
 for(unsigned layout=0;layout<16;++layout)for(unsigned mismatch=0;mismatch<2;++mismatch){
  const unsigned mode=layout/4,quality=layout%4;
  float p[15]={float(mode),.4f,.8f,-3,.71f,.4f,1,.8f,.5f,.6f,1,float(quality),52,0,1};
  const auto random=stmlib::Random::state();
  assert(prepared.stage_layout(mismatch?(mode+1)%4:mode,quality));
  assert(stmlib::Random::state()==random);
  const unsigned seed=797+layout;
  original.init(seed);prepared.accept_layout(seed);
  for(unsigned block=0;block<300;++block){
   if(block==9){original.reseed(42);prepared.reseed(42);}
   p[10]=float((block/38)%2==0);
   if(block==220)p[0]=float((mode+3)%4);
   for(unsigned i=0;i<32;++i){int sample=int((block*391+i*997)%50001)-25000;input[i]={int16_t(sample),int16_t(-sample)};}
   original.process(p,input,reference,block%47==0);
   prepared.process(p,input,actual,block%47==0,true);
   prepared.finish(actual);
   assert(!std::memcmp(reference,actual,sizeof actual) && original.frozen()==prepared.frozen());
  }
 }
}
static uint64_t texture_hash(unsigned voice){
 groove::TextureDsp dsp;dsp.init(0x125123u+voice);
 groove::TextureFrame input[32],output[32];uint64_t hash=1469598103934665603ull;
 float p[15]={float(voice?3:0),.3f,.71f,2,.77f,.6f,.85f,.7f,.3f,.6f,0,0,1,0,1};
 for(unsigned block=0;block<2048;++block){
  if(block%317==0)dsp.reseed(117u*block+voice);
  p[10]=float((block/83)%2);p[14]=float((block/29)%2);
  for(unsigned i=0;i<32;++i){auto x=int16_t(int((i*101u+block*107u)%51001)-25500);input[i]={x,int16_t(-x)};}
  dsp.process(p,input,output,block%33==0,true);dsp.finish(output);
  for(auto f:output){hash=(hash^uint16_t(f.l))*1099511628211ull;hash=(hash^uint16_t(f.r))*1099511628211ull;}
 }
 return hash;
}
static void independent_texture_streams(){
 uint64_t expected[2]={texture_hash(0),texture_hash(1)},actual[2]{};
 assert(expected[0]!=expected[1]);
 std::atomic<unsigned> ready{0};std::thread threads[2];
 for(unsigned i=0;i<2;++i)threads[i]=std::thread([&,i]{
  ready.fetch_add(1,std::memory_order_acq_rel);
  while(ready.load(std::memory_order_acquire)<2)std::this_thread::yield();
  actual[i]=texture_hash(i);
 });
 for(auto& t:threads)t.join();
 assert(expected[0]==actual[0] && expected[1]==actual[1]);
}
int main(){
 check_stretch_signs<clouds::RESOLUTION_16_BIT,1>();
 check_stretch_signs<clouds::RESOLUTION_16_BIT,2>();
 check_stretch_signs<clouds::RESOLUTION_8_BIT_MU_LAW,1>();
 check_stretch_signs<clouds::RESOLUTION_8_BIT_MU_LAW,2>();
 check_mono_accumulation<clouds::GRAIN_QUALITY_LOW>();
 check_mono_accumulation<clouds::GRAIN_QUALITY_MEDIUM>();
 check_mono_accumulation<clouds::GRAIN_QUALITY_HIGH>();
 check_grain_resolution<clouds::RESOLUTION_16_BIT>();
 check_grain_resolution<clouds::RESOLUTION_8_BIT>();
 check_grain_resolution<clouds::RESOLUTION_8_BIT_DITHERED>();
 check_grain_resolution<clouds::RESOLUTION_8_BIT_MU_LAW>();
 independent_texture_streams();check_prepared_layouts();check_stretch_search();check_spectral_random_schedule();for(unsigned mode=0;mode<4;++mode)for(unsigned quality=0;quality<4;++quality){groove::TextureDsp dsp;dsp.init(7);float p[15]={float(mode),.5f,1,0,1,.5f,1,1,1,1,0,float(quality),52,0,0};groove::TextureFrame in[32],out[32];for(unsigned frame=0;frame<128000;frame+=32){for(unsigned i=0;i<32;++i)in[i]={int16_t(900*sinf(float(frame+i)*.086394f)),int16_t(900*sinf(float(frame+i)*.086394f))};dsp.process(p,in,out,frame%1600==0);}dsp.init(7);std::printf("mode %u quality %u reset OK\n",mode,quality);}}
