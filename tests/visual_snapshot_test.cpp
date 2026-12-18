#include "engine.h"
#include "groove.h"
#include <cassert>
#include <memory>
#include <vector>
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
}
