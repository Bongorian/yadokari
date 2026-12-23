#include "engine.h"
#include "native_stress_project.h"
#include "groove.h"
#include <cassert>
#include <memory>
#include <vector>
static uint32_t tick;
static uint32_t audit_clock(){return ++tick;}
int main() {
 auto project=std::make_unique<groove::ProjectState>();
 groove::make_empty_project(*project);
 auto engine=std::make_unique<groove::Engine>(48000);
 assert(engine->stage_project(*project));
 std::vector<float> audio(2*2500);
 engine->render(audio.data(),8);
 auto frame=std::make_unique<groove::AudioVisualFrame>();
 assert(!engine->pop_visual(*frame)); // partial snapshots are never published
 assert(engine->stage_project(*project));
 const auto current=engine->staged_generation();
 engine->render(audio.data(),8); // project replacement invalidates partial frame
 assert(!engine->pop_visual(*frame));
 for(unsigned i=0;i<320;++i) engine->render(audio.data(),8);
 bool seen=false;
 while(engine->pop_visual(*frame)) { assert(frame->generation==current); seen=true; }
 assert(seen);
 // Starve the consumer for several frames. Once space becomes available
 // the producer must publish fresh audio without another full frame delay.
 for(unsigned i=0;i<10;++i)engine->render(audio.data(),2400);
 const auto now=engine->samples_rendered();
 assert(engine->pop_visual(*frame) && engine->pop_visual(*frame));
 engine->render(audio.data(),400);
 assert(engine->pop_visual(*frame) && frame->sample>=now);
 groove::hardware::set_active_profile(groove::hardware::decode(0xd03115));
 auto pi4=std::make_unique<groove::Engine>(48000);
 assert(pi4->stage_project(*project));
 pi4->render(audio.data(),24);
 assert(!pi4->pop_visual(*frame));
 assert(pi4->stage_project(*project));
 const auto latest=pi4->staged_generation();
 for(unsigned i=0;i<12;++i)pi4->render(audio.data(),24);
 assert(pi4->pop_visual(*frame) && frame->generation==latest);
 // Move the requested control from a pending row to an already built
 // row. The current snapshot keeps the old request. The next uses the new
 // one. Repeat across slot reuse.
 auto display=std::make_unique<groove::Engine>(48000);
 project->tracks[15].level=.37f;
 project->tracks[0].level=.61f;
 assert(display->stage_project(*project));
 for(unsigned n=0;n<8;++n){
  const unsigned target=n%2?0:15;
  display->visual_control(0,target,1);
  display->render(audio.data(),24);
  assert(!display->pop_visual(*frame));
  display->visual_control(0,15-target,1);
  display->render(audio.data(),2376);
  assert(display->pop_visual(*frame));
  assert(frame->controls_target[0]==((target<<16)|1u));
  assert(frame->controls_value[0]==project->tracks[target].level);
  assert(frame->sample==1+n*2400u);
  assert(!display->pop_visual(*frame));
 }
 // Replace a sounding project between two 20 Hz snapshots. The first
 // frame in the silent project must not import the old metering window.
 groove::make_empty_project(*project);
 project->tracks[0].instrument=groove::Instrument::PolySaw;
 assert(display->stage_project(*project));
 assert(display->submit({groove::CommandType::Trigger,0,0,127}));
 display->render(audio.data(),1280);
 assert(display->pop_visual(*frame));
 bool sounded=false;
 for(unsigned i=1024;i<1280*2;++i)if(audio[i]!=0)sounded=true;
 assert(sounded);
 groove::make_empty_project(*project);
 assert(display->stage_project(*project));
 display->render(audio.data(),512);
 assert(display->pop_visual(*frame));
 assert(frame->generation==display->staged_generation());
 assert(frame->peak[0]==0 && frame->master_peak==0);
 for(float value:frame->master_wave)assert(value==0);
 for(float value:frame->waveform[0])assert(value==0);
 // At 300 BPM a sixteenth is exactly one snapshot period. Keep
 // the frame cadence while avoiding the block that launches the chord.
 auto stress=std::make_unique<groove::Engine>(48000);
 groove::make_native_stress_project(*project,2);
 assert(stress->stage_project(*project));
 assert(stress->submit({groove::CommandType::Start,0,0,0}));
 std::vector<float> main(6*2400);
 for(unsigned n=0;n<6;++n){
  unsigned slices=0;
  for(unsigned block=0;block<100;++block){
   auto& audit=stress->render_audit();
   audit.begin(audit_clock,tick,true);
   stress->render(audio.data(),24);
   // A single header or row per 500 us quantum. Each timed slice
   // advances the synthetic clock by exactly one tick.
   assert(audit.sample().visual<=1);
   slices+=audit.sample().visual;
   for(unsigned j=0;j<24;++j)
    main[n*2400+block*24+j]=(audio[j*2]+audio[j*2+1])*.5f;
  }
  assert(slices==17);
  assert(stress->pop_visual(*frame));
  assert(frame->sample==frame->taps.sample);
  for(unsigned j=0;j<512;++j){
   const auto end=frame->sample+j;
   assert(frame->taps.pcm[2][j]==(end<512?0:main[end-512]));
  }
  assert(frame->sample>n*2400+24 && frame->sample<=n*2400+289);
  assert(!stress->pop_visual(*frame));
 }
}
