#pragma once
#include "project.h"

namespace groove {
// A task-side snapshot of the global strips, independent of clip selection.
// Preserve both mixer endpoints so a subsequent morph does not undo recall.
struct LiveMix {
 static constexpr uint16_t ids[]={1,2,5,10};
 static_assert(morph_index(1)<kCommonMorphParameters && morph_index(2)<kCommonMorphParameters &&
               morph_index(5)<kCommonMorphParameters && morph_index(10)<kCommonMorphParameters);
 struct Strip {
  float level,pan,delay,reverb,audio_gain,audio_pan;
  float a[4],b[4];
 } strips[kTracks]{};
 uint16_t mute=0,solo=0;
 uint8_t morph_set=0;
 struct Macro {float value;bool active;} macros[8]{};

 void read(const ProjectState& project){
  mute=project.muted_tracks;
  solo=project.solo_tracks;
  morph_set=project.morph_set;
  for(unsigned i=0;i<8;++i)macros[i]={project.macros[i].value,project.macros[i].active};
  for(unsigned t=0;t<kTracks;++t){
   auto& s=strips[t];
   const auto& track=project.tracks[t];
   s.level=track.level;s.pan=track.pan;
   s.delay=track.delay_send;s.reverb=track.reverb_send;
   s.audio_gain=project.audio[t].gain;s.audio_pan=project.audio[t].pan;
   for(unsigned i=0;i<4;++i){
    const unsigned row=morph_index(ids[i]);
    s.a[i]=project.morph_a[t].values[row];
    s.b[i]=project.morph_b[t].values[row];
   }
  }
 }
 void apply(ProjectState& project)const{
  // Undo may run after the performer switched Morph sets. The inactive
  // sets are stored in numerical order with the active set omitted.
  const unsigned slot=morph_set<project.morph_set?morph_set:morph_set?morph_set-1:0;
  auto* a=morph_set==project.morph_set?project.morph_a:project.morph_extra_a[slot];
  auto* b=morph_set==project.morph_set?project.morph_b:project.morph_extra_b[slot];
  project.muted_tracks=mute;
  project.solo_tracks=solo;
  for(unsigned i=0;i<8;++i){
   project.macros[i].value=macros[i].value;
   project.macros[i].active=macros[i].active;
  }
  for(unsigned t=0;t<kTracks;++t){
   const auto& s=strips[t];
   auto& track=project.tracks[t];
   track.level=s.level;track.pan=s.pan;
   track.delay_send=s.delay;track.reverb_send=s.reverb;
   project.audio[t].gain=s.audio_gain;project.audio[t].pan=s.audio_pan;
   for(unsigned i=0;i<4;++i){
    const unsigned row=morph_index(ids[i]);
    a[t].values[row]=s.a[i];
    b[t].values[row]=s.b[i];
   }
  }
 }
};
struct LiveMixEdit {LiveMix before,after;};
}
