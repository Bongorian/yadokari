// PERFORM > GESTURE > SHIFT + Top6 recalls the last 32 track steps.
// A note and its measured length must be one undoable step edit.
#include <memory>
#include "performance.h"
#include <cassert>
#include <cstdio>
using namespace groove;
namespace {
unsigned enabled_steps(const ProjectState& p, unsigned track) {
 unsigned n = 0;
 for (const auto& s : track_at(p,0,track).steps) if (s.enabled) ++n;
 return n;
}
void gate_and_queue_test(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 project->tracks[0].instrument=Instrument::PolySaw;
 auto engine=std::make_unique<Engine>(8000);
 assert(engine->stage_project(*project));
 float out[512]{};
 auto send=[&](const Command& c,unsigned frames=0){
  assert(engine->submit(c));engine->render(out,frames);
 };
 send({CommandType::Start,0,0,0},1);
 Command key{CommandType::Trigger,0,0,105};key.scalar=60;key.parameter=2;
 send(key,125);
 send(key,250); // Reusing the pad closes the previous onset.
 EngineEvent e;
 while(engine->pop_event(e)){}
 // Leave one slot for the capacity notice. Neither note may be lost.
 for(unsigned i=0;i<1022;++i)send({CommandType::ArmNoteRecord,0,0,0});
 send({CommandType::CaptureRetro,0,0,1});
 bool notice=false;
 while(engine->pop_event(e)){
  assert(e.type!=EngineEventType::RecordedNote);
  notice|=e.type==EngineEventType::RecordCapacity;
 }
 assert(notice && !engine->event_dropped());
 send({CommandType::CaptureRetro,0,0,1});
 unsigned notes=0;
 while(engine->pop_event(e))if(e.type==EngineEventType::RecordedNote){
  assert(e.captured_gate==(notes?24:12)); // 1,000 samples per step.
  ++notes;
 }
 assert(notes==2);
 // Wrap both bitmap words. Keep only the newest 128 strikes and cap
 // the final, still-held key at four steps.
 for(unsigned i=0;i<130;++i){
  key.value=uint16_t(1+i%127);
  send(key,16);
 }
 for(unsigned i=0;i<16;++i)engine->render(out,256);
 send({CommandType::CaptureRetro,0,0,0});
 notes=0;
 while(engine->pop_event(e))if(e.type==EngineEventType::RecordedNote){
  assert(e.scalar==float(1+(notes+2)%127));
  assert(e.captured_gate==(notes==127?384:2));
  ++notes;
 }
 assert(notes==128);
}
} // namespace
int main() {
 gate_and_queue_test();
 Engine engine(8000);
 ProjectState project; make_empty_project(project);project.tracks[0].instrument=Instrument::PolySaw;assert(engine.stage_project(project));
 Performance perf(engine, project);
 float buf[512];
 auto render = [&](int n) { for (int i = 0; i < n; ++i) { engine.render(buf, 256); perf.poll(); } };
 assert(perf.play());
 render(48); // transport running, ~12 steps in
 assert(enabled_steps(project, 0) == 0);
 // Play a note from the pads in Keyboard mode (never armed).
 perf.set_mode(UiMode::Keyboard);
 assert(perf.pad(5, 0x10, 3000));
 render(4);
 assert(perf.pad(5, 0x20, 0));
 render(4);
 // Nothing is written until CAPTURE is pressed.
 assert(enabled_steps(project, 0) == 0);
 assert(perf.capture_quantized());
 assert(perf.capture_retro());
 render(8);
 assert(enabled_steps(project, 0) == 1);
 const StepState* hit = nullptr;
 for (const auto& s : track_at(project,0,0).steps) if (s.enabled) hit = &s;
 assert(hit && hit->velocity > 0 && hit->note <= 127);
 assert(hit->gate==98); // 1024 samples at 120 BPM, 8 kHz
 assert(hit->microtiming == 0); // quantised capture lands on grid
 std::printf("capture wrote step note=%u vel=%u\n", hit->note, hit->velocity);
 // The ring is consumed: a second capture adds nothing.
 assert(perf.capture_retro());
 render(8);
 assert(enabled_steps(project, 0) == 1);
 // The capture is an ordinary undoable edit.
 assert(perf.undo());
 render(2);
 assert(enabled_steps(project, 0) == 0);
 std::printf("capture undo ok\n");
 // Unquantised capture also lands (microtiming preserved by the
 // shared conversion; exact offset depends on play timing).
 assert(perf.capture_toggle_quantize());
 assert(!perf.capture_quantized());
 assert(perf.pad(7, 0x10, 3000));
 render(3);
 assert(perf.pad(7, 0x20, 0));
 render(3);
 assert(perf.capture_retro());
 render(8);
 assert(enabled_steps(project, 0) == 1);
 for(const auto& step:track_at(project,0,0).steps)if(step.enabled)assert(step.gate==74);
 std::printf("unquantised capture ok\n");
 std::printf("capture test passed\n");
 return 0;
}
