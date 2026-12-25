#pragma once
#include "../note_transform.h"

namespace groove { namespace ui {
// The edit views show programmed notes before live transposition, mutation,
// trigger conditions or voice allocation. Chords share the main note's gate.
inline unsigned step_pitches(const ConstTrackView& track,const StepState& step,uint8_t (&out)[kStepNotes]){
 if(!step.enabled)return 0;
 unsigned count=0;
 for(unsigned i=0;i<kStepNotes;++i){
  const int note=i?step.chord[i-1]:step.note;
  if(note>=128)continue;
  int source=int(track.root_note)+note-60;
  source=source<0?0:source>127?127:source;
  int pitch=source+track.transpose;
  out[count++]=step.chromatic?uint8_t(pitch<0?0:pitch>127?127:pitch):transform_note(source,track);
 }
 return count;
}
inline bool black_key(unsigned pitch){return (0x54au>>(pitch%12))&1u;}
struct KeyMap {
 uint8_t pad[128]{};
 bool active[128]{};
 int low=128,high=-1;
 void include(int n){if(n<low)low=n;if(n>high)high=n;}
 void select(unsigned n){active[n]=true;include(int(n));}
 // Use a stable range for the whole pad bank, including every inversion
 // currently assigned. A press only changes highlights.
 void fit(){
  if(high<0)return;
  low=low/12*12;
  if(black_key(high))++high;
  if(high-low<23)high=low+23;
  if(high>127){high=127;low=96;}
 }
};
struct RollSpan {
 int start,end;
 // Tick 96 is the next step. A ratchet divides both period and gate.
 static RollSpan hit(const StepState& step,int column,int index,int width,int columns){
  const int repeats=step.ratchet?step.ratchet:1;
  const int ticks=(column*96+step.microtiming)*repeats+index*96;
  const int scale=columns*96*repeats;
  return {ticks*width/scale,(ticks+step.gate)*width/scale};
 }
};
}}
