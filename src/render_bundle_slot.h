#pragma once
#include <stdint.h>
#include <string.h>
#include "texture_fir.h"
#include "texture_dsp.h"
#include "spectral_voices.h"
#include "formant_voice.h"
#include "wavetable_voice.h"
#include "virtual_analog_voice.h"
namespace groove {
// W2 render-ahead job bundles (DESIGN_MULTICORE_ARCH.md section 4).
// The canonical DSP owner builds a bundle at the render control boundary
// for an already-sounding voice whose inputs are provably constant over
// the coming 192-frame window: the parameter set is resolved once by the
// owner (only when resolution reduces to clamped bases), the trigger list
// is empty by construction (any note event changes the voice instance or
// epoch and invalidates the bundle), and the worker advances only the
// bundle's private copy of the voice state. The owner consumes whole
// 24-frame sub-blocks in window order and adopts the worker's checkpointed
// state at each consumed sub-block boundary. Canonical voice state is only
// ever overwritten by an adopted checkpoint, so a late or invalid bundle
// always falls back to the canonical render of the same samples.
struct BundleVoiceState {
 union {
  AdditiveVoice additive;
  PhaseDistVoice phase_dist;
  FormantVoice formant;
  WavetableVoice wavetable;
  VirtualAnalogVoice virtual_analog; // trigger bank detached
 };
 BundleVoiceState(){}
 ~BundleVoiceState(){}
};
struct RenderBundleJob {
 static constexpr unsigned kFrames=192,kSubFrames=24,kSubBlocks=kFrames/kSubFrames,kMaxParams=kVirtualAnalogParameterCount,kMaxRefresh=6;
 // Written by the owner before publish(); immutable while queued/running.
 const void* key=nullptr;
 unsigned voice_key=0,track=0,instrument=0;
 uint64_t start_sample=0,automation_tick=0;
 unsigned generation=0;uint32_t epoch=0,instance=0;
 float frequency=0,env0=0;bool released=false;
 unsigned frames=kFrames;
 uint8_t param_count=0,refresh_count=0;
 uint16_t refresh_offset[kMaxRefresh]{};
 float values[kMaxParams]{};
 // Written by the worker after publish (live state is its private copy).
 TextureFirWork fir{};
 TextureFrame input_pcm[16];
 BundleVoiceState live{};
 BundleVoiceState checkpoint[kSubBlocks]{};
 float out[kFrames]{};float env[kFrames]{};
 float env_live=0;unsigned next_sub=0,remaining_work=0;
 alignas(64) unsigned progress=0; // completed sub-blocks, release-published
 unsigned state=0; // RenderBundleSlot::JobState, atomic
};
struct BundleCounts {
 uint64_t fir_adopted=0,fir_late=0,up_adopted=0,up_late=0,second_down_adopted=0,second_down_late=0,submitted=0,adopted_subblocks=0,adopted_samples=0,late=0,invalidated=0,replayed_samples=0,checked=0,mismatch=0;
};
// Worker entry point (engine_bundles.cpp): renders one sub-block of the job
// into out/env, checkpoints the private state, publishes progress.
// Returns false when the job has no sub-blocks left.
bool render_bundle_job(RenderBundleJob& job);
class RenderBundleSlot {
public:
 static constexpr unsigned capacity=48; // 16 main voices + 32 poly voices
 using Render=bool(*)(RenderBundleJob&);
 enum JobState:unsigned {Empty,Building,Queued,Running,Complete,Dead};
 explicit RenderBundleSlot(bool second_worker=false):workers_(second_worker?2u:1u){}
 void set_render(Render render){render_=render;}
 void worker_ready(unsigned lane=0){
  if(lane>=workers_)return;
  lanes_[lane].fpcr=fpcr();
  __atomic_store_n(&lanes_[lane].ready,1u,__ATOMIC_RELEASE);
 }
 unsigned queued_quanta(unsigned lane)const{
  return lane<workers_?__atomic_load_n(&lanes_[lane].work,__ATOMIC_RELAXED):0;
 }
 unsigned worker_blocks(unsigned lane)const{
  return lane<workers_?__atomic_load_n(&lanes_[lane].blocks,__ATOMIC_RELAXED):0;
 }
 bool disabled()const{return disabled_;}
 void disable(){disabled_=true;}
 RenderBundleJob* claim(){
  if(disabled_)return nullptr;
  if(!fpcr_checked_){
   const auto owner_fpcr=fpcr();
   for(unsigned lane=0;lane<workers_;++lane){
    if(!__atomic_load_n(&lanes_[lane].ready,__ATOMIC_ACQUIRE))return nullptr;
    if(lanes_[lane].fpcr!=owner_fpcr){disable();return nullptr;}
   }
   fpcr_checked_=true;
  }
  // The audio owner is the sole producer. Skip its live jobs without
  // touching worker-written cache lines. Retired jobs may still be Dead,
  // so the consumer's release of Empty remains the reuse barrier.
  for(uint64_t mask=candidates_;mask;mask&=mask-1){
   const unsigned i=unsigned(__builtin_ctzll(mask));
   auto& job=jobs_[i];
   if(__atomic_load_n(&job.state,__ATOMIC_ACQUIRE)==Empty){
    candidates_&=~(uint64_t(1)<<i);
    __atomic_store_n(&job.state,unsigned(Building),__ATOMIC_RELEASE);
    job.progress=0;job.next_sub=0;job.fir.direction=TextureFirWork::Direction::None;
    return &job;
   }
  }
  return nullptr;
 }
 void publish(RenderBundleJob& job){
  ++counts_.submitted;
  __atomic_store_n(&job.state,unsigned(Queued),__ATOMIC_RELEASE);
  const unsigned i=index(job);
  // FIR jobs finish in one dispatch. Both workers can claim these,
  // even when a display transfer or a long voice pins the other lane.
  if(workers_==2 && job.fir.direction!=TextureFirWork::Direction::None){
   __atomic_store_n(&fir_deadline_[i],job.start_sample,__ATOMIC_RELAXED);
   __atomic_fetch_or(&fir_ready_,uint64_t(1)<<i,__ATOMIC_RELEASE);
   wake();
   return;
  }
  unsigned lane=i % workers_;
  // FIR windows take one dispatch. Voice jobs yield every 24 frames.
  // No producer reads worker-owned state when balancing queues.
  if(workers_==2 && queued_quanta(lane)>queued_quanta(lane^1))lane^=1;
  job.remaining_work=job.fir.direction==TextureFirWork::Direction::None && job.frames?
   1+(job.frames-1)/RenderBundleJob::kSubFrames:1;
  __atomic_fetch_add(&lanes_[lane].work,job.remaining_work,__ATOMIC_RELAXED);
  __atomic_fetch_or(&lanes_[lane].pending,uint64_t(1)<<i,__ATOMIC_RELEASE);
  wake();
 }
 // Retire a job the owner no longer tracks. Queued/running jobs go through
 // Dead so their storage is never rewritten under the worker; the worker
 // frees Dead jobs in process_one().
 void retire(RenderBundleJob& job){
  candidates_|=uint64_t(1)<<index(job);
  unsigned state=__atomic_load_n(&job.state,__ATOMIC_ACQUIRE);
  while(state==Building || state==Complete || state==Queued || state==Running){
   unsigned next=(state==Building || state==Complete)?Empty:Dead;
   if(__atomic_compare_exchange_n(&job.state,&state,next,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return;
  }
 }
 // Each publication has one consumer through retirement. Empty is
 // released only after the old lane has cleared its pending bit.
 bool process_one(unsigned lane=0){
  if(!render_ || lane>=workers_)return false;
  auto& worker=lanes_[lane];
  uint64_t pending=__atomic_load_n(&worker.pending,__ATOMIC_ACQUIRE);
  const uint64_t shared=workers_==2?__atomic_load_n(&fir_ready_,__ATOMIC_ACQUIRE):0;
  if(!(pending|shared))return false;
  unsigned chosen=capacity;
  uint64_t earliest=UINT64_MAX;
  for(;pending;pending&=pending-1){
   const unsigned i=unsigned(__builtin_ctzll(pending));
   auto& job=jobs_[i];
   const unsigned state=__atomic_load_n(&job.state,__ATOMIC_ACQUIRE);
   if(state==Dead){
    __atomic_fetch_sub(&worker.work,job.remaining_work,__ATOMIC_RELAXED);
    __atomic_fetch_and(&worker.pending,~(uint64_t(1)<<i),__ATOMIC_RELAXED);
    __atomic_store_n(&job.state,unsigned(Empty),__ATOMIC_RELEASE);
    continue;
   }
   // A single consumer owns this lane. Even during concurrent retirement,
   // the publisher cannot reclaim its inputs until this consumer stores Empty.
   const uint64_t due=job.start_sample+job.next_sub*RenderBundleJob::kSubFrames;
   if(chosen==capacity || due<earliest){earliest=due;chosen=i;}
  }
  // The pending mask alone is not ownership. Inspect only the atomic
  // priority mirror until a successful claim. A stale read on reuse can
  // affect priority but cannot expose a previous job's payload.
  unsigned fir=capacity;
  for(uint64_t mask=shared;mask;mask&=mask-1){
   const unsigned i=unsigned(__builtin_ctzll(mask));
   const uint64_t due=__atomic_load_n(&fir_deadline_[i],__ATOMIC_RELAXED);
   if(due<earliest || (due==earliest && fir==capacity)){earliest=due;fir=i;}
  }
  if(fir!=capacity){
   const uint64_t bit=uint64_t(1)<<fir;
   if(!(__atomic_fetch_and(&fir_ready_,~bit,__ATOMIC_ACQ_REL)&bit))return true;
   auto& task=jobs_[fir];
   unsigned state=Queued;
   if(__atomic_compare_exchange_n(&task.state,&state,unsigned(Running),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
    render_(task); // FIR kernels always complete in one pass.
    __atomic_store_n(&worker.blocks,__atomic_load_n(&worker.blocks,__ATOMIC_RELAXED)+1u,__ATOMIC_RELAXED);
    state=Running;
    if(__atomic_compare_exchange_n(&task.state,&state,unsigned(Complete),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return true;
   }
   // A queued or running job was retired. No consumer can access
   // its payload after this release, including across slot reuse.
   __atomic_store_n(&task.state,unsigned(Empty),__ATOMIC_RELEASE);
   return true;
  }
  if(chosen==capacity)return false;
  auto& job=jobs_[chosen];
  unsigned state=Queued;
  if(!__atomic_compare_exchange_n(&job.state,&state,unsigned(Running),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)
     && state!=Running)return true;
  const bool more=render_(job);
  const unsigned done=more && job.remaining_work>1?1u:more?0u:job.remaining_work;
  job.remaining_work-=done;
  __atomic_fetch_sub(&worker.work,done,__ATOMIC_RELAXED);
  __atomic_store_n(&worker.blocks,__atomic_load_n(&worker.blocks,__ATOMIC_RELAXED)+1u,__ATOMIC_RELAXED);
  if(!more){
   // Clear the old publication before allowing the producer to reuse its bit.
   __atomic_fetch_and(&worker.pending,~(uint64_t(1)<<chosen),__ATOMIC_RELAXED);
   state=Running;
   if(!__atomic_compare_exchange_n(&job.state,&state,unsigned(Complete),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
    __atomic_store_n(&job.state,unsigned(Empty),__ATOMIC_RELEASE);
  }
  return true;
 }
 unsigned progress(const RenderBundleJob& job)const{return __atomic_load_n(&job.progress,__ATOMIC_ACQUIRE);}
 unsigned index(const RenderBundleJob& job)const{return unsigned(&job-jobs_);}
 RenderBundleJob& at(unsigned i){return jobs_[i];}
 BundleCounts counts()const{return counts_;}
 void note_adopted(unsigned subblocks,unsigned samples){counts_.adopted_subblocks+=subblocks;counts_.adopted_samples+=samples;}
 void note_fir(bool ready,TextureFirWork::Direction direction){
  if(ready)++counts_.fir_adopted;else ++counts_.fir_late;
  if(direction==TextureFirWork::Direction::Upsample){if(ready)++counts_.up_adopted;else ++counts_.up_late;}
  if(direction==TextureFirWork::Direction::EarlyDownsample){if(ready)++counts_.second_down_adopted;else ++counts_.second_down_late;}
 }
 void note_late(){++counts_.late;}
 void note_invalidated(){++counts_.invalidated;}
 void note_replayed(unsigned samples){counts_.replayed_samples+=samples;}
 void note_checked(){++counts_.checked;}
 void note_mismatch(){++counts_.mismatch;}
private:
 RenderBundleJob jobs_[capacity]{};
 Render render_=nullptr;
 BundleCounts counts_{};
 uint64_t candidates_=UINT64_MAX>>(64-capacity);
 struct alignas(64) Lane {uint64_t fpcr=0,pending=0;unsigned ready=0,blocks=0,work=0;};
 static_assert(capacity<=64 && __atomic_always_lock_free(sizeof(uint64_t),nullptr));
 Lane lanes_[2]{};
 alignas(64) uint64_t fir_ready_=0;
 uint64_t fir_deadline_[capacity]{};
 const unsigned workers_;
 bool fpcr_checked_=false,disabled_=false;
 static uint64_t fpcr(){
#if defined(__aarch64__)
  uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;
#else
  return 0;
#endif
 }
 static void wake(){
#if defined(GROOVE_MULTICORE_DISPLAY) && defined(__aarch64__)
  asm volatile("dsb ishst\n\tsev" ::: "memory");
#endif
 }
};
}
