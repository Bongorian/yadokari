#include "engine.h"
#include "performance.h"
#include "project_codec.h"
#include "voice_seed.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <memory>
#include <cstdio>
#include <atomic>
#include <thread>
#include <vector>
#include "stmlib/utils/random.h"
using namespace groove;
static std::vector<float> render_resonator(unsigned voice) {
 constexpr unsigned blocks = 600;
 std::vector<float> pcm(blocks * 48);
 ResonatorDsp dsp;
 assert(dsp.ready());
 dsp.init(1101 + voice);
 for(unsigned b = 0; b < blocks; ++b) {
  if(b % 79 == 0) dsp.reseed(68213u * b + voice);
  rings::Patch patch{float((b / 33) % 9) / 8, .72f, .6f, .35f};
  rings::PerformanceState state{};
  state.strum = b % 37 == 0;
  state.internal_exciter = true;
  state.tonic = 12;
  state.note = float(30 + voice * 11 + (b / 49) % 13);
  float input[24]{};
  if(b % 19 == 0) input[3] = .13f;
  float* frame = pcm.data() + b * 48;
  dsp.process((b / 100 + voice) % 3, 4, patch, state, input, frame, frame + 24);
 }
 return pcm;
}

static void independent_resonators() {
 const uint32_t shared = stmlib::Random::state();
 const std::vector<float> first = render_resonator(0), second = render_resonator(1);
 assert(first != second);
 std::atomic<unsigned> ready{0};
 std::vector<float> result[2];
 std::thread threads[2];
 for(unsigned i = 0; i < 2; ++i) {
  threads[i] = std::thread([&,i] {
   ready.fetch_add(1);
   while(ready.load() != 2) std::this_thread::yield();
   result[i] = render_resonator(i);
  });
 }
 for(auto& thread : threads) thread.join();
 assert(stmlib::Random::state() == shared);
 assert(!std::memcmp(first.data(), result[0].data(), first.size() * sizeof(float)));
 assert(!std::memcmp(second.data(), result[1].data(), second.size() * sizeof(float)));
}

static void silent_external_input(){
 auto direct=std::make_unique<ResonatorDsp>(),zero=std::make_unique<ResonatorDsp>();
 for(unsigned voices=1;voices<=4;++voices){
  direct->init(77);zero->init(77);
  for(unsigned block=0;block<900;++block){
   const unsigned model=(block/71)%6;
   rings::PerformanceState state{};state.strum=block%19==0;
   state.internal_exciter=(block/37)%2;state.tonic=12;state.note=43+(block/43)%30;
   rings::Patch patch{.3f,.72f,.6f,.35f};
   float in[24]{},a[48],b[48];const bool impulse=block%53==19;
   if(impulse)in[3]=.6f;
   direct->process(model,voices,patch,state,impulse?in:nullptr,a,a+24);
   zero->process(model,voices,patch,state,in,b,b+24);
   assert(!std::memcmp(a,b,sizeof a));
  }
 }
}

int main(){
 silent_external_input();
 independent_resonators();
 auto project=std::make_unique<ProjectState>();auto engine=std::make_unique<Engine>(48000);
 auto reference=std::make_unique<ResonatorDsp>();float main[48]{},l[24]{},r[24]{},input[24]{};
 double maximum=0;
 for(unsigned model=0;model<3;++model)for(unsigned pitch=36;pitch<=84;pitch+=12){
  make_empty_project(*project);project->random_seed=0x12345678;
  auto track=track_at(*project,0,0);track.instrument=Instrument::Resonator;
  track.resonator.values[0]=float(model);track.resonator.values[1]=2;
  assert(engine->stage_project(*project));engine->render(main,0);
  assert(engine->start_live_record(false,2400,19)); // Track 1 dry, pre mixer/FX
  Command on{CommandType::MidiInput,0,uint8_t(pitch),0x90};on.scalar=100;assert(engine->submit(on));
  // W1: the note event owns the resonator random stream from its first
  // block; the engine reseeds at note-on with note_event_seed(project seed,
  // track, step tick, pitch, ordinal). This scenario is a stopped transport
  // (tick 0) and the first note-on of the pitch (ordinal 0), so the
  // reference is initialised with that event seed. Pre-W1 the stream came
  // from the bare project seed at init; old-version identity is not
  // required, within-version determinism is what this comparison pins.
  reference->init(note_event_seed(project->random_seed,0,0,pitch,0));
  for(unsigned frame=0;frame<2400;frame+=24){
   rings::Patch patch{.5f,.5f,.5f,.5f};rings::PerformanceState state{};
   state.internal_exciter=true;state.tonic=12;state.note=float(pitch)-12;state.strum=frame==0;
   reference->process(model,4,patch,state,input,l,r);
   engine->render(main,24);
   for(unsigned i=0;i<24;++i){LiveRecordFrame received;assert(engine->pop_live_record(received));
    double error=fmax(fabs(double(received.l)-l[i]),fabs(double(received.r)-r[i]));if(error>maximum)maximum=error;
   }
  }
  assert(engine->live_record_done() && !engine->live_record_failed());engine->finish_live_record();
 }
 std::printf("Resonator Engine dry capture vs native adapter: 15 cases max error %.9g\n",maximum);
 assert(maximum==0);
 // All eight native parameter IDs follow the same lock/automation/macro chain.
 for(unsigned id=600;id<608;++id){auto t=track_at(*project,0,0);const auto* d=parameter_descriptor(id);assert(set_track_parameter(t,id,d->maximum));assert(track_parameter(t,id)==d->maximum);assert(parameter_at(parameter_index(id))==id);}
 Performance perf(*engine,*project);perf.set_mode(UiMode::Synth);
 assert(perf.set_instrument(Instrument::Resonator));assert(perf.core_parameter(0)==engine_target(Instrument::Resonator,0));
 assert(perf.soft_key(2));assert(perf.core_parameter(0)==engine_target(Instrument::Resonator,1) && perf.core_parameter(2)==engine_target(Instrument::Resonator,7));
 assert(perf.knob_parameter(3)==0 && !perf.knob(3,1000));
 assert(perf.knob(0,-1000));assert(track_at(*project,0,0).resonator.values[1]==1);
}
