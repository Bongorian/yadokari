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
 groove::hardware::set_active_profile(groove::hardware::decode(0xd03115));
 auto pi4=std::make_unique<groove::Engine>(48000);
 assert(pi4->stage_project(*project));
 pi4->render(audio.data(),24);
 assert(!pi4->pop_visual(*frame));
 assert(pi4->stage_project(*project));
 const auto latest=pi4->staged_generation();
 for(unsigned i=0;i<12;++i)pi4->render(audio.data(),24);
 assert(pi4->pop_visual(*frame) && frame->generation==latest);
}
