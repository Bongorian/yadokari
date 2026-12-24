#pragma once
#include <stdint.h>
#include "voice_budget.h"
#include "hardware_profile.h"
namespace groove {
// Pi 4 / 1.5 GHz costs per 24 output frames. Authored T1/T3 calibration
// (docs/dsp-efficiency.md) replaces only measured Resonator model2 / Texture mode0 mono q1
// averages, with ceil(observed *1.25). Unmeasured variants retain their costs.
// Burst reservation protects the 192-frame render-ahead from synchronized work.
enum class ElasticBank:uint8_t {Fixed,Strings,Granular};
struct NativeCost {
 uint16_t average_us=0,burst_us=0;
 ElasticBank bank=ElasticBank::Fixed;
};
struct NativeCostTable {const NativeCost* values=nullptr;uint8_t count=0,qualities=1;};
inline constexpr NativeCost kResonatorCosts[]={{18,48},{33,80},{21,80}};
inline constexpr NativeCost kTextureCosts[]={
 {33,90},{21,81},{33,90},{30,88},
 {32,300},{30,280},{32,300},{30,260},
 {22,75},{21,75},{23,70},{23,60},
 {34,1133},{25,600},{27,1131},{23,600}};
class NativeBudget {
 NativeCost held_[16]{};
 unsigned average_=0,burst_=0;
 unsigned sum_=0,frames_=0;
 bool credit_=false;
 void restart_window(){sum_=frames_=0;credit_=false;}
 bool can_extend(NativeCost cost)const{
  if(!credit_ || cost.bank==ElasticBank::Fixed || !hardware::pi4_audio_clock_ready())return false;
  // Do not infer the cost of a different synthesis algorithm from a quiet
  // bank. An admission consumes the entire measurement, even on a chord.
  for(const auto& voice:held_)
   if(voice.average_us && voice.bank!=cost.bank)return false;
  return true;
 }
public:
 static constexpr unsigned average_limit=VoiceBudget::voice_us,burst_limit=1200;
 // Perf port (item 1, recalibrated form adopted 2026-11-15): the AVERAGE limit scales with the
 // board profile (sustained voices are what the faster board buys), but
 // the BURST limit does NOT scale. The burst reservation protects the
 // 192-frame render-ahead against synchronised work -- a real-time
 // wall, not a throughput budget. On device: full 2984 scaling overran
 // the 500us deadline (v1020 cases 94-97: over500 212-396 per case),
 // and a 1500 cap still overran on the burst-600 Texture modes
 // (v1027 stress cases 130/132: over500 188/94, max-us ~720), while
 // the unscaled limit matches the baseline's clean deadline record.
 // Costs are denominated at 1.5 GHz. The clock-qualified Pi 4B has
 // 20% more cycles. Keep the synchronized burst ceiling unchanged.
 static unsigned average_limit_scaled(){
  return hardware::pi4_audio_clock_ready()?350u:hardware::scaled(average_limit);
 }
 static unsigned burst_limit_scaled(){return burst_limit;}
 // Audio-owner only. One fresh 128 ms observation can fund one additional
 // track. The complete graph, including FX and recording, is timed. Even a
 // single tight block revokes unused credit, never a sounding voice.
 void observe(unsigned elapsed,unsigned lead){
  if(average_<12u*29 || !elapsed || elapsed>=475 || lead<54 || !hardware::pi4_audio_clock_ready()){
   restart_window();
   return;
  }
  sum_+=elapsed;
  if(++frames_==256){
   credit_=sum_<=256u*317;
   frames_=sum_=0;
  }
 }
 bool admit(unsigned track,NativeCost cost){
  if(track>=16)return false;
  const NativeCost previous=held_[track];
  if(previous.average_us==cost.average_us && previous.burst_us==cost.burst_us && previous.bank==cost.bank)return true;
  const unsigned average=average_-previous.average_us+cost.average_us;
  const unsigned burst=burst_-previous.burst_us+cost.burst_us;
  // A clock drop blocks new load. Allow cost reductions on sustained
  // voices even when the remaining mix still exceeds the lower limit.
  if(burst>burst_limit_scaled())return false;
  if(average>average_limit_scaled() && (average>average_ || burst>burst_) &&
     (previous.average_us || !can_extend(cost)))return false;
  restart_window();
  held_[track]=cost;
  average_=average;
  burst_=burst;
  return true;
 }
 void release(unsigned track){
  if(track>=16)return;
  if(held_[track].average_us)restart_window();
  average_-=held_[track].average_us;
  burst_-=held_[track].burst_us;
  held_[track]={};
 }
 void clear(){
  for(auto& cost:held_)cost={};
  average_=burst_=0;restart_window();
 }
 bool held(unsigned track)const{return track<16 && held_[track].average_us;}
 unsigned count()const{unsigned n=0;for(auto c:held_)n+=c.average_us!=0;return n;}
};
}
