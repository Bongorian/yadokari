#include "texture_dsp.h"
#include "alloc_policy.h"
#include "clouds/dsp/granular_processor.h"
#include "stmlib/utils/random.h"
#include <string.h>
namespace groove {
struct TextureDsp::Impl {
 clouds::GranularProcessor processor;
 alignas(16) uint8_t large[kLargeBytes],small[kSmallBytes];
 clouds::ShortFrame input[32],output[32];
};
unsigned TextureDsp::allocation_bytes(){return sizeof(Impl);}
TextureDsp::TextureDsp():impl_(alloc_new<Impl>()){}
TextureDsp::~TextureDsp(){delete impl_;delete spare_;}
void TextureDsp::initialize(Impl& storage){
 memset(static_cast<void*>(&storage),0,sizeof storage);
 storage.processor.Init(storage.large,kLargeBytes,storage.small,kSmallBytes);
}
bool TextureDsp::stage_layout(unsigned mode,unsigned quality){
 if(!spare_)spare_=alloc_new<Impl>();
 if(!spare_)return false;
 initialize(*spare_);
 auto& processor=spare_->processor;
 processor.set_playback_mode(clouds::PlaybackMode(mode));
 processor.set_quality(int(quality));
 // Fresh layout construction has no sample, pending spectrum or grain and
 // does not use stmlib's shared random stream.
 processor.Prepare();
 staged_layout_=int(mode*4+quality);
 return true;
}
void TextureDsp::accept_layout(uint32_t seed){
 Impl* old=impl_;impl_=spare_;spare_=old;
 prepared_layout_=staged_layout_;reseed(seed);freeze_=trigger_=false;
}
void TextureDsp::init(uint32_t seed){
 if(!impl_)return;
 initialize(*impl_);prepared_layout_=-1;reseed(seed);freeze_=trigger_=false;
}
void TextureDsp::reseed(uint32_t seed){seed_=seed;if(impl_)impl_->processor.Seed(seed);}
bool TextureDsp::frozen()const{return impl_ && impl_->processor.frozen();}
void TextureDsp::process(const float* p,const TextureFrame* input,TextureFrame* output,bool strum,bool split){
 if(!impl_){memset(output,0,32*sizeof *output);return;}
 const unsigned mode=unsigned(p[0]),quality=unsigned(p[11]);
 const bool prepared=prepared_layout_==int(mode*4+quality);
 if(prepared_layout_>=0 && !prepared)init(seed_); // A lock or edit selected another layout.
 prepared_layout_=-1;
 auto& dsp=impl_->processor;dsp.set_playback_mode(clouds::PlaybackMode(unsigned(p[0])));dsp.set_quality(int(p[11]));
 // One deterministic Prepare per audio quantum, on the same DSP owner.
 // Prepare intentionally clears Freeze on buffer/mode reset as upstream does.
 auto& q=*dsp.mutable_parameters();q.position=p[1];q.size=p[2];q.pitch=p[3];q.density=p[4];q.texture=p[5];q.dry_wet=p[6];q.stereo_spread=p[7];q.feedback=p[8];q.reverb=p[9];
 bool freeze=p[10]>=.5f,trigger=p[13]>=.5f;
 if(!prepared && freeze!=freeze_)dsp.set_freeze(freeze);
 freeze_=freeze;
 q.trigger=strum || (trigger && !trigger_);trigger_=trigger;q.gate=p[14]>=.5f;
 if(!prepared)dsp.Prepare();
 for(unsigned i=0;i<32;++i)impl_->input[i]={input[i].l,input[i].r};
 if(split)dsp.ProcessFirstHalf(impl_->input,impl_->output,32);
 else dsp.Process(impl_->input,impl_->output,32);
 for(unsigned i=0;i<(split?16u:32u);++i)output[i]={impl_->output[i].l,impl_->output[i].r};
}
void TextureDsp::finish(TextureFrame* output){
 if(!impl_){memset(output+16,0,16*sizeof *output);return;}
 impl_->processor.FinishSecondHalf(impl_->input,impl_->output,32);
 for(unsigned i=16;i<32;++i)output[i]={impl_->output[i].l,impl_->output[i].r};
}
}
