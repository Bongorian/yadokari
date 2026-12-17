#pragma once
#include "generative.h"

namespace groove {
// Count MIDI pitches instead of sorting up to 144 inputs x 4 octaves on
// every tick. Each input contributes at most once to any one pitch.
class LiveArp {
 uint8_t counts_[128]{};
 unsigned total_=0;
public:
 void add(unsigned note,unsigned octaves){
  for(unsigned o=0;o<octaves && note<128;++o,note+=12){
   ++counts_[note];
   ++total_;
  }
 }
 // The input list is in hardware/MIDI slot order. Resolve equal pitches
 // in that order, including collisions between different octaves.
 template<class Note>
 bool select(const uint8_t* slots,unsigned count,Note note,unsigned octaves,
             unsigned direction,unsigned index,uint32_t& random,
             unsigned& selected,unsigned& offset)const{
  if(!total_)return false;
  unsigned rank=index%total_;
  if(direction==1)rank=total_-1-rank;
  else if(direction==2 && total_>1){
   const unsigned cycle=2*(total_-1);
   const unsigned phase=index%cycle;
   rank=phase<total_?phase:cycle-phase;
  }else if(direction==3)rank=next_random(random)%total_;
  if(count==1){
   selected=slots[0];
   offset=12*rank;
   return true;
  }
  unsigned pitch=0;
  while(rank>=counts_[pitch])rank-=counts_[pitch++];
  for(unsigned i=0;i<count;++i){
   const unsigned base=note(slots[i]);
   if(base>pitch || pitch-base>=12*octaves || (pitch-base)%12)continue;
   if(rank){--rank;continue;}
   selected=slots[i];
   offset=pitch-base;
   return true;
  }
  return false;
 }
};
}
