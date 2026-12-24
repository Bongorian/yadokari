// W2: render-ahead job bundles must never change the rendered PCM. The
// same project is rendered serially (no helper) and with the bundle slot
// under several worker schedules -- instant, absent, double-rate and a
// real thread -- and every mode must produce bit-identical output. The
// cross-check inside the engine additionally verifies worker results
// against the canonical render before adoption.
#include "render_bundle_slot.h"
#include "engine.h"
#include "project.h"
#include "future_factory_presets.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>
using namespace groove;

static uint64_t hash_pcm(const std::vector<float>& a){
 uint64_t h=1469598103934665603ull;
 for(float x:a){uint32_t u;std::memcpy(&u,&x,4);h^=u;h*=1099511628211ull;}
 return h;
}
static bool any_sound(const std::vector<float>& a){for(float x:a)if(x!=0.0f)return true;return false;}

static void setup_project(ProjectState& p,bool dense){
 make_empty_project(p);p.tempo=120;p.random_seed=20261116u;
 auto t0=track_at(p,0,0);t0.instrument=Instrument::Additive;
 t0.steps[0].enabled=true;t0.steps[0].note=60;t0.steps[0].velocity=100;t0.steps[0].gate=100;t0.steps[0].chord[0]=64;t0.steps[0].chord[1]=67;
 t0.steps[8].enabled=true;t0.steps[8].note=62;t0.steps[8].velocity=100;t0.steps[8].gate=100;t0.steps[8].chord[0]=65;t0.steps[8].chord[1]=69;
 auto t1=track_at(p,0,1);t1.instrument=Instrument::Formant;
 t1.steps[2].enabled=true;t1.steps[2].note=57;t1.steps[2].velocity=100;t1.steps[2].gate=100;
 t1.steps[10].enabled=true;t1.steps[10].note=60;t1.steps[10].velocity=100;t1.steps[10].gate=100;
 auto t2=track_at(p,0,2);t2.instrument=Instrument::Wavetable;
 t2.steps[0].enabled=true;t2.steps[0].note=48;t2.steps[0].velocity=100;t2.steps[0].gate=100;
 t2.steps[8].enabled=true;t2.steps[8].note=50;t2.steps[8].velocity=100;t2.steps[8].gate=100;
 auto t3=track_at(p,0,3);t3.instrument=Instrument::PhaseDist;
 t3.steps[4].enabled=true;t3.steps[4].note=65;t3.steps[4].velocity=100;t3.steps[4].gate=100;
 t3.steps[12].enabled=true;t3.steps[12].note=64;t3.steps[12].velocity=100;t3.steps[12].gate=100;
 auto t4=track_at(p,0,4);t4.instrument=Instrument::PlaitsMacro;t4.plaits_model=18;
 t4.steps[0].enabled=true;t4.steps[0].note=60;t4.steps[0].velocity=100;t4.steps[0].chord[0]=64;t4.steps[0].chord[1]=67;
 t4.steps[8].enabled=true;t4.steps[8].note=62;t4.steps[8].velocity=100;t4.steps[8].chord[0]=65;t4.steps[8].chord[1]=69;
 if(dense){
  auto t5=track_at(p,0,5);t5.instrument=Instrument::Additive;
  for(unsigned s=0;s<16;s+=2){t5.steps[s].enabled=true;t5.steps[s].note=uint8_t(55+(s%5));t5.steps[s].velocity=100;t5.steps[s].gate=25;t5.steps[s].chord[0]=uint8_t(59+(s%5));}
  auto t6=track_at(p,0,6);t6.instrument=Instrument::Wavetable;
  t6.wavetable.values[WavetableWarpMode]=1;t6.wavetable.values[WavetableWarpAmount]=.63f;
  t6.wavetable.values[WavetablePmRatio]=1.5f;t6.wavetable.values[WavetablePmAmount]=.37f;
  for(unsigned s=0;s<16;s+=4){t6.steps[s].enabled=true;t6.steps[s].note=uint8_t(43+s/4);t6.steps[s].velocity=100;t6.steps[s].gate=40;}
 }
}

enum class Pump { None, Instant, Double, Thread, TwoThreads };
struct RenderResult { std::vector<float> pcm; BundleCounts counts; double ms=0; };

static RenderResult render_project(ProjectState& p,unsigned frames,Pump pump,bool sync_first_batch=false){
 auto e=std::make_unique<Engine>(48000);
 assert(e->stage_project(p,nullptr));
 RenderBundleSlot slot(pump==Pump::TwoThreads);slot.set_render(&render_bundle_job);
 if(pump!=Pump::None){e->set_bundle_helper(&slot);}
 std::atomic<bool> stop{false};
 std::thread workers[2];
 const unsigned lanes=pump==Pump::TwoThreads?2u:1u;
 std::atomic<unsigned> ready{0},drained{0};
 std::atomic<bool> drain{false};
 if(pump==Pump::Thread || pump==Pump::TwoThreads){
  for(unsigned lane=0;lane<lanes;++lane)workers[lane]=std::thread([&,lane]{
   slot.worker_ready(lane);
   ++ready;
   while(!stop.load(std::memory_order_acquire)){
    if(drain.load(std::memory_order_acquire)){
     while(slot.process_one(lane)){}
     drained.fetch_or(1u<<lane);
    }else if(!slot.process_one(lane))std::this_thread::yield();
   }
  });
  while(ready.load()!=lanes)std::this_thread::yield();
 } else if(pump!=Pump::None){
  slot.worker_ready();
 }
 std::vector<float> out;out.reserve(size_t(frames)*2);
 float block[48]{};
 e->render(block,0);
 assert(e->submit({CommandType::Start,0,0,0}));
 auto t_begin=std::chrono::steady_clock::now();
 unsigned done=0;
 while(done<frames){
  unsigned n=frames-done<24?frames-done:24;
  e->render(block,n);
  out.insert(out.end(),block,block+2*n);
  done+=n;
  // Identity checks require actual worker adoption even when the producer
  // can run an entire project in one CPU timeslice. Give the first batch
  // a deterministic handoff, then race normally. Timed runs never pause.
  if(sync_first_batch && slot.counts().submitted>=lanes){
   drain.store(true,std::memory_order_release);
   while(drained.load()!=(1u<<lanes)-1)std::this_thread::yield();
   drain.store(false,std::memory_order_release);
   sync_first_batch=false;
  }
  if(pump==Pump::Instant){while(slot.process_one()){}}
  else if(pump==Pump::Double){slot.process_one();slot.process_one();}
 }
 auto t_end=std::chrono::steady_clock::now();
 stop.store(true,std::memory_order_release);
 for(auto& worker:workers)if(worker.joinable())worker.join();
 if(pump==Pump::TwoThreads){assert(slot.worker_blocks(0)>0 && slot.worker_blocks(1)>0);}
 RenderResult result;
 result.pcm=std::move(out);
 result.counts=e->bundle_counts();
 result.ms=std::chrono::duration<double,std::milli>(t_end-t_begin).count();
 return result;
}

static void test_identity(){
 ProjectState p;setup_project(p,false);
 auto serial=render_project(p,192000,Pump::None);
 assert(any_sound(serial.pcm));
 auto instant=render_project(p,192000,Pump::Instant);
 auto nopump=render_project(p,192000,Pump::None);
 auto dbl=render_project(p,192000,Pump::Double);
 auto threaded=render_project(p,192000,Pump::Thread,true);
 auto instant2=render_project(p,192000,Pump::Instant);
 for(unsigned run=0;run<2;++run){
  auto dual=render_project(p,192000,Pump::TwoThreads,true);
  assert(dual.pcm.size()==serial.pcm.size());
  assert(std::memcmp(dual.pcm.data(),serial.pcm.data(),serial.pcm.size()*sizeof(float))==0);
  assert(dual.counts.adopted_samples && !dual.counts.mismatch);
  std::printf("two workers run %u: PCM %016llx, %llu adopted samples\n",run+1,
              (unsigned long long)hash_pcm(dual.pcm),(unsigned long long)dual.counts.adopted_samples);
 }
 uint64_t h=hash_pcm(serial.pcm);
 std::printf("serial hash %016llx\n",(unsigned long long)h);
 assert(hash_pcm(instant.pcm)==h);
 assert(hash_pcm(nopump.pcm)==h);
 assert(hash_pcm(dbl.pcm)==h);
 assert(hash_pcm(threaded.pcm)==h);
 assert(hash_pcm(instant2.pcm)==h);
 std::printf("instant: submitted %llu adopted-samples %llu late %llu invalidated %llu replayed %llu checked %llu mismatch %llu\n",
  (unsigned long long)instant.counts.submitted,(unsigned long long)instant.counts.adopted_samples,
  (unsigned long long)instant.counts.late,(unsigned long long)instant.counts.invalidated,
  (unsigned long long)instant.counts.replayed_samples,(unsigned long long)instant.counts.checked,
  (unsigned long long)instant.counts.mismatch);
 assert(instant.counts.adopted_samples>10000);
 assert(instant.counts.checked>0); // the cross-check must demonstrably run
 assert(instant.counts.mismatch==0);
 assert(threaded.counts.adopted_samples>0);
 assert(threaded.counts.mismatch==0);
 std::puts("identity: serial == instant == double == threaded, bundles adopted, no mismatch");
}

static void test_no_worker_still_canonical(){
 // Helper attached but the worker never runs: every bundle must miss and
 // the canonical path must produce the serial result on its own.
 ProjectState p;setup_project(p,false);
 auto e=std::make_unique<Engine>(48000);
 assert(e->stage_project(p,nullptr));
 RenderBundleSlot slot;slot.set_render(&render_bundle_job);slot.worker_ready();
 e->set_bundle_helper(&slot);
 std::vector<float> out;float block[48]{};
 e->render(block,0);assert(e->submit({CommandType::Start,0,0,0}));
 unsigned done=0;const unsigned frames=96000;
 while(done<frames){unsigned n=frames-done<24?frames-done:24;e->render(block,n);out.insert(out.end(),block,block+2*n);done+=n;}
 auto serial=render_project(p,frames,Pump::None);
 assert(hash_pcm(out)==hash_pcm(serial.pcm));
 auto counts=e->bundle_counts();
 std::printf("no-worker: submitted %llu adopted %llu late %llu\n",(unsigned long long)counts.submitted,
  (unsigned long long)counts.adopted_samples,(unsigned long long)counts.late);
 assert(counts.submitted>0);
 assert(counts.adopted_samples==0);
 std::puts("no-worker: canonical fallback is bit-identical, zero adoptions");
}

static void test_dense_events(){
 ProjectState p;setup_project(p,true);
 auto serial=render_project(p,192000,Pump::None);
 auto instant=render_project(p,192000,Pump::Instant);
 auto threaded=render_project(p,192000,Pump::Thread);
 assert(any_sound(serial.pcm));
 assert(hash_pcm(instant.pcm)==hash_pcm(serial.pcm));
 assert(hash_pcm(threaded.pcm)==hash_pcm(serial.pcm));
 std::printf("dense: invalidated %llu replayed %llu adopted %llu mismatch %llu\n",
  (unsigned long long)instant.counts.invalidated,(unsigned long long)instant.counts.replayed_samples,
  (unsigned long long)instant.counts.adopted_samples,(unsigned long long)instant.counts.mismatch);
 assert(instant.counts.mismatch==0);
 std::puts("dense events: assisted render keeps bit-identity");
}

static void test_release_inside_adopted_subblock(){
 auto project=std::make_unique<ProjectState>();
 make_empty_project(*project);project->tracks[0].instrument=Instrument::Additive;
 auto run=[&](RenderBundleSlot* helper,float* pcm){
  auto engine=std::make_unique<Engine>(48000);
  engine->set_bundle_helper(helper);
  assert(engine->stage_project(*project));
  engine->render(pcm,0);
  assert(engine->submit({CommandType::Trigger,0,0,100}));
  engine->render(pcm,24);engine->render(pcm+48,24);
  if(helper)while(helper->process_one()){}
  engine->render(pcm+96,5);
  assert(engine->submit({CommandType::NoteOff,0,0,0}));
  engine->render(pcm+106,24);
  return engine->bundle_counts();
 };
 float serial[154]{},assisted[154]{};
 run(nullptr,serial);
 RenderBundleSlot slot;slot.set_render(&render_bundle_job);slot.worker_ready();
 const auto counts=run(&slot,assisted);
 assert(counts.invalidated==1 && counts.replayed_samples==5);
 assert(std::memcmp(serial,assisted,sizeof serial)==0);
}

static void test_heavy_timing(){
 ProjectState p;make_empty_project(p);p.tempo=120;p.random_seed=99;
 for(unsigned t=0;t<8;++t){
  auto tr=track_at(p,0,t);tr.instrument=Instrument::Additive;
  for(unsigned s=0;s<16;s+=2){tr.steps[s].enabled=true;tr.steps[s].note=uint8_t(48+t+(s%4));tr.steps[s].velocity=100;tr.steps[s].gate=100;tr.steps[s].chord[0]=uint8_t(52+t);tr.steps[s].chord[1]=uint8_t(55+t);tr.steps[s].chord[2]=uint8_t(59+t);}
 }
 auto serial=render_project(p,96000,Pump::None);
 auto threaded=render_project(p,96000,Pump::Thread);
 assert(any_sound(serial.pcm));
 assert(hash_pcm(threaded.pcm)==hash_pcm(serial.pcm));
 std::printf("heavy additive scene (8 tracks, chords): serial %.1f ms, threaded %.1f ms for 96000 frames (%.2f us per 24-frame block serial, %.2f threaded); adopted %llu samples\n",
  serial.ms,threaded.ms,serial.ms*1000.0/4000.0,threaded.ms*1000.0/4000.0,
  (unsigned long long)threaded.counts.adopted_samples);
 std::puts("heavy timing: threaded render is bit-identical (times above)");
}

static std::atomic<bool> worker_entered{false}, finish_job{false};

static bool complete_on_signal(RenderBundleJob&){
 worker_entered.store(true,std::memory_order_release);
 while(!finish_job.load(std::memory_order_acquire))std::this_thread::yield();
 return false;
}

static void test_retirement_racing_completion(){
 RenderBundleSlot slot;
 slot.set_render(&complete_on_signal);
 std::atomic<bool> ready{false},stop{false};
 std::thread worker([&]{
  slot.worker_ready();
  ready.store(true,std::memory_order_release);
  while(!stop.load(std::memory_order_acquire))if(!slot.process_one())std::this_thread::yield();
 });
 while(!ready.load(std::memory_order_acquire))std::this_thread::yield();
 for(unsigned i=0;i<100000;++i){
  auto* job=slot.claim();assert(job && slot.index(*job)==0);
  worker_entered.store(false,std::memory_order_relaxed);
  finish_job.store(false,std::memory_order_relaxed);
  slot.publish(*job);
  while(!worker_entered.load(std::memory_order_acquire))std::this_thread::yield();
  finish_job.store(true,std::memory_order_release);
  slot.retire(*job);
  unsigned state;
  do {state=__atomic_load_n(&job->state,__ATOMIC_ACQUIRE);} while(state==RenderBundleSlot::Dead);
  assert(state==RenderBundleSlot::Empty);
 }
 stop.store(true,std::memory_order_release);
 worker.join();
}

// VA voices, main and Layer children (a Jupiter-style two-VA pad), are bundled
// too; the owner keeps Layer gain/pan/detune and the trigger-bank memo.
static void setup_va_project(ProjectState& p){
 auto q=std::make_unique<ProjectState>();assert(make_future_factory_preset(*q,7));
 make_empty_project(p);p.tempo=120;p.random_seed=20261119u;
 // Exercise the last VA parameter at its actual array index.
 q->tracks[0].virtual_analog.values[23]=2;
 q->tracks[0].virtual_analog.values[25]=0.73f;
 auto t0=track_at(p,0,0);t0.instrument=Instrument::VirtualAnalog;t0.virtual_analog=q->tracks[0].virtual_analog;
 t0.steps[0].enabled=true;t0.steps[0].note=48;t0.steps[0].velocity=100;t0.steps[0].gate=100;
 t0.steps[8].enabled=true;t0.steps[8].note=50;t0.steps[8].velocity=100;t0.steps[8].gate=100;
 auto t1=track_at(p,0,1);t1.instrument=Instrument::Layer;t1.layer.count=2;
 for(unsigned i=0;i<2;++i){auto& part=t1.layer.parts[i];part.sound.instrument=Instrument::VirtualAnalog;part.sound.virtual_analog=q->tracks[0].virtual_analog;part.level=.55f;part.pan=i?.4f:-.4f;part.detune=i?9:-9;}
 t1.steps[0].enabled=true;t1.steps[0].note=60;t1.steps[0].velocity=100;t1.steps[0].gate=100;t1.steps[0].chord[0]=64;t1.steps[0].chord[1]=67;
 t1.steps[8].enabled=true;t1.steps[8].note=62;t1.steps[8].velocity=100;t1.steps[8].gate=100;t1.steps[8].chord[0]=65;t1.steps[8].chord[1]=69;
}
static void test_va_layer(){
 auto p=std::make_unique<ProjectState>();setup_va_project(*p);
 auto serial=render_project(*p,192000,Pump::None);
 auto instant=render_project(*p,192000,Pump::Instant);
 auto dbl=render_project(*p,192000,Pump::Double);
 auto threaded=render_project(*p,192000,Pump::Thread);
 assert(any_sound(serial.pcm));
 const uint64_t h=hash_pcm(serial.pcm);
 assert(hash_pcm(instant.pcm)==h && hash_pcm(dbl.pcm)==h && hash_pcm(threaded.pcm)==h);
 std::printf("va/layer: submitted %llu adopted-samples %llu late %llu invalidated %llu checked %llu mismatch %llu; serial %.1f ms threaded %.1f ms\n",
  (unsigned long long)instant.counts.submitted,(unsigned long long)instant.counts.adopted_samples,(unsigned long long)instant.counts.late,
  (unsigned long long)instant.counts.invalidated,(unsigned long long)instant.counts.checked,(unsigned long long)instant.counts.mismatch,serial.ms,threaded.ms);
 assert(instant.counts.adopted_samples>100000 && instant.counts.checked>0 && instant.counts.mismatch==0 && threaded.counts.mismatch==0);
 std::puts("va/layer: VA and Layer-child VA bundles are bit-identical to the serial render");
}

static void test_dense_bundle_starts(Instrument instrument){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 for(unsigned t=0;t<16;++t)project->tracks[t].instrument=instrument;
 auto serial=std::make_unique<Engine>();auto engine=std::make_unique<Engine>();auto slot=std::make_unique<RenderBundleSlot>();
 slot->set_render(&render_bundle_job);slot->worker_ready();engine->set_bundle_helper(slot.get());
 assert(engine->stage_project(*project) && serial->stage_project(*project));float pcm[48]{},reference[48]{};engine->render(pcm,0);serial->render(reference,0);
 for(unsigned t=0;t<16;++t){
  Command note{CommandType::Trigger,uint8_t(t),0,100};note.parameter=1;note.scalar=float(48+t);
  assert(engine->submit(note) && serial->submit(note));
 }
 unsigned visited=0,maximum=0,renewal_peak=0;
 for(unsigned b=0;b<64;++b){
  const auto before=slot->counts().submitted;engine->render(pcm,24);serial->render(reference,24);
  assert(std::memcmp(pcm,reference,sizeof pcm)==0);
  const unsigned starts=unsigned(slot->counts().submitted-before);
  if(starts>maximum)maximum=starts;
  if(b>=16 && starts>renewal_peak)renewal_peak=starts;
  for(unsigned i=0;i<RenderBundleSlot::capacity;++i){
   const auto& job=slot->at(i);
   if(job.state==RenderBundleSlot::Queued)visited|=1u<<job.track;
  }
  while(slot->process_one()){}
 }
 std::fprintf(stderr,"dense bundle engine %u, track mask %04x, peak submissions %u, adopted %llu samples\n",unsigned(instrument),visited,maximum,(unsigned long long)slot->counts().adopted_samples);
 assert(renewal_peak==2);
 assert(visited==0xffff && maximum==(instrument==Instrument::VirtualAnalog?2u:16u) && slot->counts().adopted_samples && !slot->counts().mismatch);
 std::printf("16 held tracks (engine %u) received bundles, peak %u starts per quantum\n",unsigned(instrument),maximum);
}
static void earliest_deadline(){
 auto slot=std::make_unique<RenderBundleSlot>();slot->worker_ready();
 slot->set_render([](RenderBundleJob& job){++job.next_sub;return job.next_sub<job.frames;});
 auto queue=[&](uint64_t sample,unsigned blocks){
  auto* job=slot->claim();assert(job);job->start_sample=sample;job->frames=blocks;
  slot->publish(*job);return job;
 };
 auto* first=queue(100,8);auto* other=queue(100,8);
 assert(slot->process_one() && first->next_sub==1);
 auto* urgent=queue(101,1);
 assert(slot->process_one() && other->next_sub==1);
 assert(slot->process_one() && urgent->next_sub==1 && first->next_sub==1);
 slot->retire(*other);slot->retire(*urgent);
 while(slot->process_one()){}
 assert(first->next_sub==8 && other->next_sub==1);
 slot->retire(*first);
 for(unsigned i=0;i<RenderBundleSlot::capacity;++i)assert(slot->claim());
}

// Occupy the entire pool with two consumer lanes. A retired queued job
// cannot be reused until its own consumer has acknowledged retirement.
static void saturated_pool(){
 auto slot=std::make_unique<RenderBundleSlot>(true);
 slot->worker_ready(0);slot->worker_ready(1);
 slot->set_render([](RenderBundleJob&){return false;});
 for(unsigned i=0;i<RenderBundleSlot::capacity;++i){
  auto* job=slot->claim();assert(job && slot->index(*job)==i);
  slot->publish(*job);
 }
 assert(!slot->claim());
 for(unsigned i=0;i<RenderBundleSlot::capacity;++i)slot->retire(slot->at(i));
 assert(!slot->claim());
 assert(!slot->process_one(1));
 for(unsigned i=1;i<RenderBundleSlot::capacity;i+=2){
  auto* job=slot->claim();assert(job && slot->index(*job)==i);
 }
 assert(!slot->claim());
 assert(!slot->process_one(0));
 for(unsigned i=0;i<RenderBundleSlot::capacity;i+=2){
  auto* job=slot->claim();assert(job && slot->index(*job)==i);
 }
 for(unsigned i=0;i<RenderBundleSlot::capacity;++i)slot->retire(slot->at(i));
 assert(slot->claim()==&slot->at(0));
}

static void uneven_queues(){
 auto slot=std::make_unique<RenderBundleSlot>(true);
 slot->worker_ready(0);slot->worker_ready(1);
 slot->set_render([](RenderBundleJob&){return false;});
 for(unsigned i=0;i<5;++i){
  auto* job=slot->claim();assert(job==&slot->at(i));
  job->start_sample=i;
  if(i!=3)slot->publish(*job);
 }
 // 0 and 2 are on lane zero. Lane one receives 4 after 1, even
 // though both lanes were busy when slot 4 was published.
 assert(slot->process_one(1) && slot->process_one(1));
 assert(!slot->process_one(1));
 assert(slot->at(4).state==RenderBundleSlot::Complete);
 assert(slot->at(2).state==RenderBundleSlot::Queued);
 for(unsigned i=0;i<5;++i)slot->retire(slot->at(i));
 assert(!slot->process_one(0));
 for(unsigned i=0;i<5;++i)assert(slot->at(i).state==RenderBundleSlot::Empty);
}
static void mixed_lengths(){
 auto slot=std::make_unique<RenderBundleSlot>(true);
 slot->worker_ready(0);slot->worker_ready(1);
 slot->set_render([](RenderBundleJob& job){return ++job.next_sub<job.frames/24;});
 for(unsigned i=0;i<3;++i){
  auto* job=slot->claim();assert(job);
  job->frames=i?24:192;
  slot->publish(*job);
 }
 assert(slot->queued_quanta(0)==8 && slot->queued_quanta(1)==2);
 assert(slot->process_one(0) && slot->queued_quanta(0)==7);
 slot->retire(slot->at(0));
 assert(!slot->process_one(0) && !slot->queued_quanta(0));
 assert(slot->process_one(1) && slot->process_one(1) && !slot->queued_quanta(1));
}
static void shared_fir(){
 auto slot=std::make_unique<RenderBundleSlot>(true);
 slot->worker_ready(0);slot->worker_ready(1);
 slot->set_render([](RenderBundleJob& j){
  assert(j.fir.direction==TextureFirWork::Direction::Upsample);
  assert(!j.progress);j.progress=1;return false;
 });
 for(unsigned round=0;round<12;++round){
  for(unsigned i=0;i<RenderBundleSlot::capacity;++i){
   auto* job=slot->claim();assert(job);
   job->start_sample=500-i;
   job->fir.direction=TextureFirWork::Direction::Upsample;
   slot->publish(*job);
  }
  slot->retire(slot->at(0));
  assert(slot->process_one(round%2));
  assert(slot->at(RenderBundleSlot::capacity-1).state==RenderBundleSlot::Complete);
  std::thread other([&]{while(slot->process_one(1)){}});
  while(slot->process_one(0)){}
  other.join();
  assert(slot->at(0).state==RenderBundleSlot::Empty);
  for(unsigned i=1;i<RenderBundleSlot::capacity;++i){
   assert(slot->at(i).state==RenderBundleSlot::Complete && slot->at(i).progress==1);
   slot->retire(slot->at(i));
  }
 }
}
int main(){
 shared_fir();
 mixed_lengths();
 uneven_queues();
 saturated_pool();
 earliest_deadline();
 test_dense_bundle_starts(Instrument::VirtualAnalog);
 test_dense_bundle_starts(Instrument::Additive);
 test_retirement_racing_completion();
 std::printf("sizeof RenderBundleJob %zu, slot %zu\n",sizeof(RenderBundleJob),sizeof(RenderBundleSlot));
 test_identity();
 test_no_worker_still_canonical();
 test_dense_events();
 test_release_inside_adopted_subblock();
 test_heavy_timing();
 test_va_layer();
 std::puts("Render Bundle: all W2 host checks passed");
}
