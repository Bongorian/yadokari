#include "rings/dsp/string_core.h"
#define String ReferenceString
#define DampingFilter ReferenceDampingFilter
#define kDelayLineSize ReferenceDelayLineSize
#include "../third_party/mutable/rings/dsp/string.h"
#undef kDelayLineSize
#undef DampingFilter
#undef String
#include "stmlib/utils/random.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <memory>

// The accessor may escape across Init(). A caller can then excite the line
// with no nonzero sample ever arriving on the Process input.
static void check_external_delay_access(bool dispersion) {
 auto candidate = std::make_unique<rings::String>();
 auto oracle = std::make_unique<rings::ReferenceString>();
 candidate->Init(dispersion);
 oracle->Init(dispersion);
 stmlib::RandomStream stream{72613};
 stmlib::Random::Seed(stream.state);
 float input[24]{};
 auto compare_block = [&]() {
  float left[24]{}, right[24]{}, expected_left[24]{}, expected_right[24]{};
  candidate->Process(input, left, right, 24, stream);
  oracle->Process(input, expected_left, expected_right, 24);
  assert(stream.state == stmlib::Random::state());
  assert(std::memcmp(left, expected_left, sizeof left) == 0);
  assert(std::memcmp(right, expected_right, sizeof right) == 0);
  return std::any_of(left, left + 24, [](float x) { return x != 0; });
 };
 for (unsigned i = 0; i < 50; ++i) assert(!compare_block());
 auto* line = candidate->mutable_string();
 auto* expected_line = oracle->mutable_string();
 for (unsigned pass = 0; pass < 2; ++pass) {
  if (pass) {
   candidate->Init(dispersion);
   oracle->Init(dispersion);
  }
  line->Write(0.25f);
  expected_line->Write(0.25f);
  bool heard = false;
  for (unsigned i = 0; i < 40; ++i) heard |= compare_block();
  assert(heard);
 }
}

// Exercise both seams, the feedback boundary, and reversed vector lanes
// independently of the string's note and pickup interpolation.
static void check_history_span() {
 stmlib::DelayLine<float, 64> line;
 line.Init();
 for (unsigned i = 0; i < 64; ++i) line.Write(float(i+1));
 unsigned windows = 0;
 for (unsigned i = 0; i < 64; ++i) {
  assert(!line.HermiteHistory(24,24));
  assert(!line.HermiteHistory(62,24));
  for (unsigned tap : {25u, 33u, 61u}) {
   const auto* history = line.HermiteHistory(tap,24);
   if (!history) continue;
   ++windows;
   auto copy = [&] (int offset) { return line.Read(size_t(int(tap)+offset)); };
   for (int offset = -24; offset <= 2; ++offset) assert(history[offset] == copy(offset));
  }
  line.Write(float(i+65));
 }
 assert(windows == 3 * (64-26));
}

int main(){
 check_history_span();
 for(bool dispersion:{false,true}){
  check_external_delay_access(dispersion);
  auto cached=std::make_unique<rings::String>();auto reference=std::make_unique<rings::ReferenceString>();std::memset(cached.get(),0,sizeof *cached);std::memset(reference.get(),0,sizeof *reference);cached->Init(dispersion);reference->Init(dispersion);
  uint32_t random=77;
  for(unsigned block=0;block<10000;++block){
   if(block%97==0){float frequency=(block%7==0?5.f:55.f+block%1200)/48000.f,brightness=(block%99)/100.f,damping=(block%101)/100.f,position=(block%79)/80.f;cached->set_frequency(frequency);reference->set_frequency(frequency);cached->set_brightness(brightness);reference->set_brightness(brightness);cached->set_damping(damping);reference->set_damping(damping);cached->set_position(position);reference->set_position(position);}
   if(block%73==0 || (block%1000)<64){
    float amount=float(int(block%201)-100)/100;
    cached->set_dispersion(amount);reference->set_dispersion(amount);
   }
   float in[24]{},a[24]{},b[24]{},ar[24]{},br[24]{};if(block%701==0){cached->Init(dispersion);reference->Init(dispersion);}
   // First drive the empty line under moving controls, then excite it late in
   // a block. Keep rendering its decay even when the input goes back to zero.
   if(block%701>217 && block%31==0)in[block%24]=.2f;
   if(block==5879){cached->mutable_string()->Write(.13f);reference->mutable_string()->Write(.13f);}
   stmlib::RandomStream stream{random};cached->Process(in,a,b,24,stream);uint32_t next=stream.state;stmlib::Random::Seed(random);reference->Process(in,ar,br,24);assert(stmlib::Random::state()==next);random=next;
   for(unsigned i=0;i<24;++i){assert(std::isfinite(a[i]) && std::isfinite(b[i]));}assert(!std::memcmp(a,ar,sizeof a) && !std::memcmp(b,br,sizeof b));
  }
 }
}
