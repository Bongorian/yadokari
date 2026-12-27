#pragma once
#include "data_layout.h"
#include "project.h"
#include "factory_drum_assets.h"

namespace groove {
namespace demos {
// Each row is one bar. Pitches are MIDI notes. Inversions keep the keys
// near middle C as the bass moves, leaving space above for the response.
struct Bar {
 uint8_t bass, keys[3], hook[5];
};
struct Song {const char* path;uint16_t bpm;};
inline constexpr Song songs[]={
 {kFactoryStartupProject,144},{"FACTORY/DEMOS/Slipway.mgxs",172},
 {"FACTORY/DEMOS/Paper-Kite.mgxs",96},{"FACTORY/DEMOS/Moon-Pool.mgxs",122},
 {"FACTORY/DEMOS/Redline.mgxs",196},{"FACTORY/DEMOS/Foundry.mgxs",151},
 {"FACTORY/DEMOS/Callsign.mgxs",132},{"FACTORY/DEMOS/Drift.mgxs",82}
};
struct Score {
 uint8_t swing;
 Instrument bass, keys, lead;
 Bar bars[8];
};
inline constexpr Score scores[] = {
 // Jetstream. D minor, clipped sixteenths, octave bass and a rising bridge.
 {9,Instrument::Acid,Instrument::PolySaw,Instrument::FM,{
  {38,{53,60,64},{74,81,77,76,72}}, {34,{53,57,62},{74,72,69,65,69}},
  {41,{52,57,60},{72,76,77,81,79}}, {36,{52,55,62},{76,74,67,72,73}},
  {31,{53,58,62},{70,74,77,81,82}}, {34,{53,57,62},{81,77,74,72,69}},
  {36,{55,60,64},{67,72,74,76,79}}, {33,{55,61,64},{81,76,73,70,69}}
 }},
 // Slipway. A two-step break in F minor, with a half-time middle eight.
 {3,Instrument::FM,Instrument::VirtualAnalog,Instrument::PolySaw,{
  {29,{56,60,67},{72,68,75,77,72}}, {32,{55,60,63},{67,68,72,70,67}},
  {37,{53,60,65},{65,68,75,72,68}}, {39,{55,58,65},{70,77,75,67,70}},
  {34,{56,61,65},{77,80,72,73,70}}, {36,{55,58,63},{75,79,70,72,67}},
  {37,{56,60,65},{68,72,77,75,73}}, {36,{55,58,64},{79,76,73,72,64}}
 }},
 // Paper Kite. Late snares, short pickup notes against sustained FM voicings.
 {63,Instrument::PolySaw,Instrument::FM,Instrument::Resonator,{
  {33,{55,60,64},{71,72,76,79,76}}, {38,{54,60,64},{74,69,66,64,69}},
  {31,{54,59,62},{71,78,74,69,71}}, {40,{55,59,62},{67,71,74,76,66}},
  {36,{55,59,64},{67,74,76,71,67}}, {35,{54,57,62},{69,71,74,78,76}},
  {34,{53,56,62},{77,74,72,68,65}}, {40,{56,62,67},{64,68,71,74,77}}
 }},
 // Moon Pool. Echoes in 3+3+2 over a straight pulse, B Dorian.
 {23,Instrument::VirtualAnalog,Instrument::PolySaw,Instrument::FM,{
  {35,{54,57,62},{73,78,69,71,74}}, {35,{52,57,61},{76,73,69,71,66}},
  {40,{56,59,62},{68,71,78,76,74}}, {40,{54,59,62},{71,66,74,76,78}},
  {33,{52,56,61},{76,80,76,73,69}}, {37,{52,59,64},{71,73,68,71,76}},
  {38,{54,57,61},{74,69,73,78,76}}, {30,{52,57,61},{73,64,69,71,73}}
 }}
};
enum Part {Kick,Snare,Hat,Bass,Keys,Lead,Answer,Perc,Parts};
enum Section {Opening,Verse,Lift,Hook,Break,Build,Return,Turn};
struct Rhythm {
 const char *kick[2], *snare, *hat;
 uint8_t bass[5], chords[3], melody[5];
};
inline constexpr Rhythm rhythms[] = {
 {{"X...X...X...X...", "X...X...X..xX..."}, "....X..g....X...", "x.X.x.X.x.X.x.Xg", {2,5,7,10,14},{3,6,12},{0,3,6,9,14}},
 {{"X.........X....x", "X......x..X....."}, "....X..g.g..X...", "X.xgX.x.XgX.x.xg", {0,3,7,10,13},{2,8,11},{1,4,7,10,13}},
 {{"X.....x..X......", "X..x......X...x."}, "....X......gX...", "x.g.X.xgx.g.X.x.", {0,6,9,11,14},{0,7,13},{2,5,7,11,15}},
 {{"X...X...X...X...", "X...X...X...X..g"}, "....x.......X..g", "..X...Xg..X...X.", {0,3,6,10,13},{2,5,10},{0,3,6,8,14}}
};
inline void voices(ProjectState& p,unsigned id){
 const auto& s=scores[id];
 auto set=[&](Part part,const char* name,Instrument synth,float level,float pan,float send,float room){
  auto& tr=p.tracks[part];
  copy_text(tr.track_name,sizeof tr.track_name,name);
  tr.instrument=synth;tr.level=level;tr.pan=pan;tr.delay_send=send;tr.reverb_send=room;
 };
 const auto kit=id==1 || id==3?Instrument::DaisySyntheticDrums:Instrument::DaisyAnalogDrums;
 set(Kick,"Pulse",kit,id==0?.52f:.55f,0,0,0);
 set(Snare,"Wire",kit,.36f,0,0,.18f);
 set(Hat,"Alloy",kit,.19f,.23f,0,.06f);
 for(unsigned i=Kick;i<=Hat;++i){
  auto& t=p.tracks[i];
  t.root_note=i==Kick?43:i==Hat?68:56;
  t.engine_parameters[0]=i*.5f;t.engine_parameters[2]=i==Hat?.72f:.51f;
  t.engine_parameters[3]=i==Hat?.14f:.37f;
 }
 set(Bass,"Undertow",s.bass,id==0?.51f:.76f,0,0,0);
 set(Keys,"Prism",s.keys,.62f,-.18f,.16f,.32f);
 set(Lead,"Beacon",s.lead,.88f,.08f,.34f,.29f);
 set(Answer,"Skip",id==3?Instrument::Resonator:Instrument::FM,.50f,.34f,.46f,.36f);
 set(Perc,"Wood",Instrument::FM,.51f,-.45f,.12f,.16f);
 auto& bass=p.tracks[Bass];
 bass.cutoff=.45f;bass.drive=.12f;
 if(id==0){
  bass.engine_parameters[0]=.15f;bass.engine_parameters[1]=.41f;
  bass.engine_parameters[2]=.31f;bass.engine_parameters[3]=.27f;
 }
 for(unsigned i=Bass;i<Parts;++i){
  auto& t=p.tracks[i];
  if(t.instrument==Instrument::FM){
   t.engine_parameters[0]=i==Perc? .63f:i==Answer?3.f/7:1.f/7;
   t.engine_parameters[1]=i==Perc?.076f:i==Keys?.005f:i==Bass?.0011f:i==Answer?.029f:.013f;
  }
  if(t.instrument==Instrument::FM || t.instrument==Instrument::PolySaw)
   t.output_trim=i==Bass?.85f:i==Lead?2.6f:i==Keys?1.55f:1.7f;
  if(t.instrument==Instrument::VirtualAnalog){
   t.virtual_analog.values[4]=i==Bass?520:1350;
   t.output_trim=i==Bass?.32f:.65f;
  }
 }
 p.effects.delay_mix=id==3?.54f:.35f;
 p.effects.reverb_mix=id==2?.38f:.25f;
 p.effects.delay_ms=uint16_t(45000/p.tempo);
 p.effects.delay_feedback=id==3?.58f:.34f;
 p.effects.reverb_decay=id==3?.68f:.43f;
 p.macros[0].routes[0].tracks=(1<<Bass)|(1<<Keys)|(1<<Lead);
}

inline void arrange(ProjectState& p,unsigned id,unsigned pattern,Section section,unsigned bar){
 const auto& s=scores[id];
 const auto& r=rhythms[id];
 const bool bridge=section==Lift || section==Break || section==Build;
 const auto& row=s.bars[bar+(bridge?4:0)];
 const bool last=bar==3, drop=section==Break, build=section==Build;
 const bool full=section==Hook || section==Return;
 auto hit=[&](Part part,unsigned step,int pitch,int vel,int gate=84)->StepState&{
  auto& n=p.patterns[pattern].tracks[part].steps[bar*16+step];
  n.enabled=true;n.note=uint8_t(pitch);n.velocity=uint8_t(vel);n.gate=uint16_t(gate);
  return n;
 };
 auto drums=[&](Part part,const char* grid){
  for(unsigned k=0;k<16;++k){
   const char c=grid[k];
   if(c=='.' || (last && (build || section==Turn) && k>=12))continue;
   auto& n=hit(part,k,60,c=='X'?116:c=='x'?82:45,part==Kick?178:part==Snare?132:55);
   if(part==Snare && id==2)n.microtiming=18;
   if(part==Hat && c=='g')n.probability=68;
  }
 };
 if(!drop && (!build || bar>=2) && (id!=3 || section!=Opening || bar>0))drums(Kick,r.kick[bar%2]);
 if(!drop && (id!=3 || section!=Opening || bar>1))drums(Snare,r.snare);
 if(id==1 && drop)hit(Snare,8,60,104,165);
 if(!drop && (section!=Opening || bar>0 || id==1))drums(Hat,r.hat);
 if(last && !drop){
  if(build || full || section==Lift){
   for(int k=0;k<3;++k)hit(Snare,13+k,60+2*k,65+18*k,72).ratchet=build?2:1;
  }else if(section!=Turn)hit(Hat,15,60,68,75).ratchet=2;
 }
 if(drop && id==1 && !(bar%2))hit(Bass,0,row.bass,108,384);
 if(!drop && (!build || bar>0)){
  for(unsigned k=0;k<5;++k){
   if((k==2 && !full && !(bar%2)) || (k==4 && last && !full))continue;
   const int jump=k==2?12:k==4?7:k==1 && bar%2?12:0;
   auto& n=hit(Bass,r.bass[k],row.bass+jump,k==0?121:jump?87:106,k==0 && id!=0?244:jump?70:132);
   n.accent(id==0 && k==3 && bar%2);
   n.slide(id==0 && k==1 && full);
   static constexpr float cutoff[][4]={{.26f,.38f,.50f,.62f},{.51f,.63f,.75f,.87f}};
   n.locks[0]={3,cutoff[full][bar],true};
  }
 }
 for(unsigned k=0;k<3;++k){
  if((k==1 && !(full || id==3)) || (k==2 && (section==Verse || (last && section==Turn))))continue;
  auto& n=hit(Keys,r.chords[k],row.keys[0],k==0?96:70,drop || id==2?280:full?84:143);
  n.chord[0]=row.keys[1];n.chord[1]=row.keys[2];
  static constexpr float sweep[]={.22f,.43f,.64f,.85f};
  n.locks[0]={3,drop?.29f:build?sweep[bar]:.67f,true};
 }
 if(section!=Verse && section!=Build && (id!=3 || section!=Opening || bar>1)){
  for(unsigned k=0;k<5;++k){
   if((drop && k%2) || (section==Opening && bar%2 && k>1) || (section==Turn && k>3-bar))continue;
   unsigned index=section==Return && bar%2?4-k:k;
   int pitch=row.hook[index];
   if(section==Lift && k<2)pitch-=12;
   auto& n=hit(Lead,r.melody[k],pitch,k==0?117:k==2?104:86,drop?312:k==0?185:k==3?142:74);
   if(section==Return && k==4)n.ratchet=2;
  }
 }
 if(full || section==Verse || build || (bar%2 && section==Opening)){
  for(unsigned k=0;k<3;++k){
   if(full && k==1 && !bar)continue;
   const unsigned degree=(bar+k)%3;
   hit(Answer,2+k*5,row.keys[degree]+(id==2?12:24),full?65:91,build?60:118);
  }
 }
 if(!drop && section!=Opening && section!=Turn && (id!=2 || bar%2)){
  hit(Perc,3,64+bar,66,29);
  hit(Perc,11,71,88,39);
  if(bar%2)hit(Perc,14,76,55,30).ratchet=2;
 }
}

// Sample kits stay on Track 1. Each style has its own drum grid, voicing,
// melodic contours and arrangement. A dot is a rest. Digits index the riff.
enum Style {Redline, Foundry, Callsign, Drift};
struct Arrangement {
 uint8_t kit,swing;
 Instrument voices[5];
 const char* names[6];
 float levels[6];
 const char* drums[6];
 const char* grid[5];
 int8_t riff[5][8];
 uint8_t roots[8], parts[8];
};
inline constexpr Arrangement arrangements[]={
 // Redline: two-layer kick, clipped pitch-following tail, minor-second rave stabs.
 {0,0,
  {Instrument::Sampler,Instrument::PhaseDist,Instrument::PlaitsMacro,Instrument::Fm6,Instrument::WestCoast},
  {"Circuit Punch","Torn Cone","Razor","Stack","Alarm","Arc"},
  {.37f,.21f,.47f,.43f,.34f,.66f},
  {"X...X...X...X...","....x.......X...","..x...x...x...xx","..X...X...X...X.","....X.......X...","...............x"},
  {"0...0...1...0...",".0.10.2..0.1.30.","..0...1..2....0.","0..1..2.3..4.5..","...0....1...2..3"},
  {{0,1},{0,12,1,7},{12,13,7},{24,27,25,24,19,18},{7,18,12,24}},
  {31,31,32,30,31,34,32,30},{15,23,47,56,29,63,47,31}},
 // Foundry: a three-step folded oscillator set against a four-beat industrial groove.
 {1,14,
  {Instrument::Wavetable,Instrument::WestCoast,Instrument::PlaitsMacro,Instrument::PhaseDist,Instrument::Texture},
  {"Dust Press","Piston","Lathe","Sheet Metal","Sparks","Pulverize"},
  {.60f,.30f,.52f,.44f,.34f,.71f},
  {"X...X...X...X...","....x.......X..x","x.Xx..X.x.Xx..X.","......X.......X.",".........x......","...X..x....X..x."},
  {".0.1.0...2.0..3.","0..1..2..0..3..1","..0....1.....2..",".....0...1....2.","0.......1......."},
  {{0,12,7,1},{24,19,30,25},{36,42,35},{19,18,13},{0,0}},
  {29,29,29,30,29,29,35,30},{37,39,47,55,60,63,59,45}},
 // Callsign: swung two-step, a vowel call answered by a contrasting synthetic voice.
 {1,58,
  {Instrument::Fm6,Instrument::Additive,Instrument::Chimera,Instrument::Formant,Instrument::PlaitsMacro},
  {"Dust Shuffle","Rubber","Reed Organ","Caller","Operator","Pocket"},
  {.57f,.19f,.27f,.94f,.30f,.53f},
  {"X......x..X.....","....X.......X...","x.X.x.Xx..X.x.Xx","......X.......X.","....x.......X...","..........x....x"},
  {"0..1...2..0..3..","..0...1....2....","0..1.2..3.......",".........0.1..2.","...0...1.......2"},
  {{0,7,12,10},{12,15,19},{24,27,31,26},{31,27,24},{36,34,31}},
  {36,36,34,31,32,32,34,31},{27,31,63,39,28,59,63,23}},
 // Drift: tuned wood and slow partials. The granular return listens only to the kit.
 {2,24,
  {Instrument::Additive,Instrument::Resonator,Instrument::Wavetable,Instrument::PlaitsMacro,Instrument::Texture},
  {"Wood Drops","Pedal","Bowed Brass","Tide","Strings","Ice Crystals"},
  {.56f,.28f,.51f,.27f,.24f,.91f},
  {"X...............","...............x","...x.....x......","..............x.","......x.........","..X....x..x..X.."},
  {"0.......1.......",".....0......1...","0.....1....2....","...0.....1.....2","0...1...2...3..."},
  {{0,7},{31,26},{19,26,28},{36,31,28},{0,0,0,0}},
  {38,33,36,31,38,41,36,33},{33,37,45,47,62,63,51,41}}
};

inline void setup_band(ProjectState& p,Style style,const Arrangement& a){
 factory_assign_kit(p,track_at(p,0,0),a.kit);
 for(unsigned i=0;i<6;++i){
  auto& t=p.tracks[i];
  copy_text(t.track_name,sizeof t.track_name,a.names[i]);t.level=a.levels[i];
  if(i)t.instrument=a.voices[i-1];
  t.pan=i==2?-.22f:i==4?.30f:0;
  if(i>=2){t.reverb_send=style==Drift?.48f:.18f;t.delay_send=i==3 || i==4?.33f:0;}
 }
 p.effects.delay_ms=uint16_t((style==Redline?22500:45000)/p.tempo);
 p.effects.delay_mix=style==Redline?.18f:.39f;p.effects.delay_feedback=.37f;
 p.effects.reverb_mix=style==Drift?.48f:.22f;p.effects.reverb_decay=style==Drift?.72f:.36f;
 auto& t=p.tracks;
 if(style==Redline){
  auto& kick=t[0].kit.pads[0];kick.level=.45f;kick.insert_fx[0]=5;kick.insert_fx[1]=.67f;kick.insert_fx[3]=.34f;
  t[1].sample_slot=0;t[1].drive=.48f;t[1].cutoff=.51f;
  t[1].insert_fx[0]=6;t[1].insert_fx[1]=.49f;t[1].insert_fx[3]=.39f;
  t[2].phase_dist.values[0]=2;t[2].phase_dist.values[2]=.82f;t[2].phase_dist.values[8]=.035f;
  t[3].plaits_model=16;t[3].engine_parameters[0]=.73f;
  t[4].fm6.values[0]=74;
 }else if(style==Foundry){
  t[1].wavetable.values[0]=48;t[1].wavetable.values[8]=2;t[1].wavetable.values[9]=.46f;
  t[2].engine_parameters[2]=.35f;
  t[3].plaits_model=20;t[3].engine_parameters[1]=.72f;
  t[4].phase_dist.values[0]=3;t[4].phase_dist.values[3]=.56f;
 }else if(style==Callsign){
  t[1].fm6.values[0]=23;
  t[2].additive.values[3]=5;t[2].additive.values[8]=.11f;
  t[3].chimera.values[ChimeraBody-kChimeraMacroCount]=1;
  t[3].chimera.values[ChimeraVibratoDepth-kChimeraMacroCount]=19;
  t[3].engine_parameters[4]=.19f;t[3].output_trim=1.55f;
  t[4].insert_fx[0]=2;t[4].insert_fx[1]=.22f;
  t[4].formant.values[0]=1;t[4].formant.values[8]=.12f;
  t[5].plaits_model=7;
 }else{
  t[1].additive.values[3]=4;t[1].additive.values[5]=.19f;t[1].additive.values[8]=1.1f;
  t[2].resonator.values[0]=2;t[2].resonator.values[4]=.78f;
  t[3].wavetable.values[0]=27;t[3].wavetable.values[3]=.23f;t[3].wavetable.values[4]=1.4f;
  t[4].plaits_model=6;
 }
 if(t[5].instrument==Instrument::Texture){
  auto& texture=t[5].texture.values;
  texture[12]=3; // Track 1 post-fader. No line input or feedback from the master.
  texture[2]=style==Drift?.68f:.23f;texture[4]=.88f;texture[6]=1;
  texture[7]=.79f;texture[8]=.34f;texture[9]=style==Drift?.68f:.15f;
 }
}

inline void arrange_band(ProjectState& p,Style style,unsigned scene,unsigned bar){
 const auto& a=arrangements[style];
 const unsigned parts=a.parts[scene], root=a.roots[(scene*2+bar)%8];
 const bool fill=bar+1==p.song.sections[scene].bars;
 const bool fast=style==Redline, slow=style==Drift;
 auto tracks=TrackRange{p,scene};
 for(unsigned step=0;step<16;++step){
  const unsigned at=bar*16+step;
  for(unsigned pad=0;pad<6;++pad){
   char hit=a.drums[pad][step];
   if(!pad && !(parts&1))continue;
   if(fast && !pad && scene==5 && (step==11 || step==15))hit='x';
   if(fast && scene==3 && pad==1 && step%2==0)hit='x';
   if(style==Foundry && pad==5 && bar%2 && step==14)continue;
   if(!pad && style==Callsign && (bar&1) && (step==7 || step==9))hit=step==9?'X':'.';
   if(fill && step>=12 && scene!=7){
    if(pad==1 && !slow)hit=step&1?'x':'X';
    if(!pad && (scene==3 || scene==4))continue;
   }
   if(hit=='.' || (pad==3 && !(bar&1)) || (pad==4 && scene==0))continue;
   auto& k=tracks[0].kit.steps[pad][at];
   k.enabled=1;k.velocity=hit=='X'?118:66;
   if(pad==5)k.pitch_lock=int8_t(int(root)-35+int(step%3)*5);
   if(!pad && fast)k.pitch_lock=int8_t(int(root)-31);
   if(style==Foundry && pad==5 && step==11)k.delay_lock=64;
   if(fill && pad==1 && step>=14 && (scene==4 || fast))k.ratchet=2;
   if(slow && pad==3)k.reverse_lock=1;
  }
  for(unsigned i=1;i<6;++i){
   if(!(parts&(1u<<i)))continue;
   unsigned cell=style==Foundry && i==2?at%15:step;
   char code=a.grid[i-1][cell];
   if(code=='.')continue;
   unsigned index=unsigned(code-'0');
   auto& n=tracks[i].steps[at];
   n.enabled=true;n.velocity=uint8_t(index?90:112);
   n.note=uint8_t(root+a.riff[i-1][index]);
   n.gate=slow?362:fast?86:i==1?167:125;
   if(fast && i==1){n.note+=29;n.gate=288;}
   if((fast && i==3) || (style==Callsign && i==2)){
    n.chord[0]=n.note+3;n.chord[1]=n.note+7;
   }
   if(style==Callsign && (i==3 || i==4)){
    static constexpr float vowels[]={.19f,.84f,.48f,.28f};
    n.locks[0]={engine_target(a.voices[i-1],i==3?0:1),vowels[(index+bar)%4],true};
    if(i==3)n.locks[1]={engine_target(Instrument::Chimera,2),vowels[(index+2)%4],true};
    if(scene>=5 && index==1)n.note+=12;
   }else if(i==5 && a.voices[4]==Instrument::Texture){
    n.locks[0]={engine_target(Instrument::Texture,3),slow?(index%2?12.f:7.f):(index?-12.f:-5.f),true};
   }else{
    static constexpr float brightness[]={.38f,.56f,.77f,.95f};
    n.locks[0]={3,brightness[(index+scene+bar)%4],true};
    if(i>=3 && (bar&1) && scene>=5){n.note+=12;for(auto& note:n.chord)if(note<116)note+=12;}
   }
   if(fast && fill && i==2 && step>=12)n.ratchet=2;
  }
 }
}

inline constexpr unsigned synth_count=sizeof scores/sizeof *scores;
static_assert(synth_count+sizeof arrangements/sizeof *arrangements==sizeof songs/sizeof *songs);
} // namespace demos

inline constexpr unsigned kFactoryDemoCount=sizeof demos::songs/sizeof *demos::songs;
inline void make_factory_demo(ProjectState& p,unsigned id){
 make_empty_project(p);
 p.tempo=demos::songs[id].bpm;
 const bool sampled=id>=demos::synth_count;
 const auto style=sampled?demos::Style(id-demos::synth_count):demos::Redline;
 if(sampled)demos::setup_band(p,style,demos::arrangements[style]);
 else demos::voices(p,id);
 // Breaks and dub pull back earlier. Paper Kite opens into a longer second half.
 static constexpr demos::Section order[][8]={
  {demos::Opening,demos::Verse,demos::Lift,demos::Hook,demos::Break,demos::Build,demos::Return,demos::Turn},
  {demos::Opening,demos::Hook,demos::Verse,demos::Break,demos::Lift,demos::Build,demos::Return,demos::Turn},
  {demos::Opening,demos::Verse,demos::Hook,demos::Lift,demos::Break,demos::Return,demos::Build,demos::Turn},
  {demos::Opening,demos::Verse,demos::Break,demos::Build,demos::Hook,demos::Lift,demos::Return,demos::Turn}
 };
 p.song.enabled=true;p.song.loop=true;p.song.length=8;
 for(unsigned i=0;i<p.song.length;++i){
  p.song.sections[i].scene=uint8_t(i);const unsigned bars=sampled && (i==3 || i==7)?2:4;
  p.song.sections[i].bars=uint16_t(bars);
  p.patterns[i].swing=sampled?demos::arrangements[style].swing:demos::scores[id].swing;
  for(unsigned t=0;t<kTracks;++t){
   p.scenes[i].pattern_for_track[t]=uint8_t(i);
   p.patterns[i].tracks[t].length=uint16_t(bars*16);
  }
  for(unsigned bar=0;bar<bars;++bar){
   if(sampled)demos::arrange_band(p,style,i,bar);
   else demos::arrange(p,id,i,order[id][i],bar);
  }
 }
}
}
