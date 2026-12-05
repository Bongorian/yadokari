#pragma once
#include <stdint.h>
namespace groove {
struct TextureFrame {int16_t l,r;};
// Native 32 kHz / 32-frame DSP boundary. Caller owns rate conversion/routing.
class TextureDsp {
public:
 static constexpr unsigned kBlock=32,kLargeBytes=118784,kSmallBytes=65536-128;
 static unsigned allocation_bytes();
 TextureDsp();~TextureDsp();
 TextureDsp(const TextureDsp&)=delete;TextureDsp& operator=(const TextureDsp&)=delete;
 bool ready()const{return impl_!=nullptr;}
 void init(uint32_t seed=1);
 // Producer owns the spare until ApplySnapshot. No mutable DSP state is
 // shared with the audio owner. Optional spare allocation fails soft.
 bool stage_layout(unsigned mode,unsigned quality);
 void accept_layout(uint32_t seed);
 // Note-on reseed: redirect the random stream without re-initialising
 // the processor, so a note event can own the stream from its first block.
 void reseed(uint32_t seed);
 // p: mode, position, size, pitch, density, texture, blend, spread,
 // feedback, reverb, freeze, quality, input, trigger, gate.
 void process(const float* p,const TextureFrame* input,TextureFrame* output,bool strum=false,bool split=false);
 void finish(TextureFrame* output);
 bool frozen()const;
private:
 struct Impl;
 static void initialize(Impl&);
 Impl* impl_=nullptr;
 Impl* spare_=nullptr;
 int staged_layout_=-1,prepared_layout_=-1;
 uint32_t seed_=1;bool freeze_=false,trigger_=false;
};
}
