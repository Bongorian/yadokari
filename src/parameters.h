#pragma once
#include <stdint.h>
#include <math.h>
#include "fx_registry.h"
namespace groove {
enum class ParameterId : uint16_t { Level=1, Pan, Cutoff, Drive, DelaySend, Crusher, LfoDepth, LfoRate, Harmonics=32, Timbre, Morph, Decay, Color, MidiCC=128 };
enum class Interpolation : uint8_t { Linear, Logarithmic, Discrete };
enum ApplyTiming : uint8_t { ApplyLive=0, ApplyNextTrigger=1 };
struct ParameterDescriptor { uint16_t id; const char* name; float minimum,maximum,initial; Interpolation interpolation; const char* unit="%";uint8_t precision=0;float step=0.02f;uint8_t apply_timing=ApplyLive; };
inline const ParameterDescriptor* parameter_descriptor(uint16_t id) {
 static const ParameterDescriptor strip[]={
  {1,"LEVEL",0,1,0.8f,Interpolation::Linear},{2,"PAN",-1,1,0,Interpolation::Linear},
  {3,"CUTOFF",0,1,1,Interpolation::Linear},{4,"DRIVE",0,1,0,Interpolation::Linear},
  {5,"DELAY SEND",0,1,0,Interpolation::Linear},{6,"CRUSH",0,1,0,Interpolation::Linear},
  {7,"LFO DEPTH",0,1,0,Interpolation::Linear},{8,"LFO HZ",0.05f,20,1,Interpolation::Logarithmic,"Hz",1,0.1f},
  {9,"PRESSURE DEPTH",0,1,0,Interpolation::Linear},{10,"REVERB SEND",0,1,0,Interpolation::Linear},
  {11,"LFO SYNC",0,1,0,Interpolation::Discrete,"",0,1},{12,"LFO DIVISION",0,11,6,Interpolation::Discrete,"",0,1}};
 if(id>=1 && id<=12)return &strip[id-1];
 static const ParameterDescriptor master[]={
  {64,"DELAY MIX",0,1,0,Interpolation::Linear},{65,"DELAY FEEDBACK",0,0.95f,0.35f,Interpolation::Linear},{66,"DELAY TIME",1,1000,250,Interpolation::Linear,"ms",0,10},
  {67,"REVERB MIX",0,1,0,Interpolation::Linear},{68,"REVERB DECAY",0,1,0.5f,Interpolation::Linear},{69,"REVERB DAMP",0,1,0.5f,Interpolation::Linear},
  {70,"COMP THRESH",0.01f,1,0.5f,Interpolation::Logarithmic,"%",0,0.02f},{71,"COMP RATIO",1,20,4,Interpolation::Logarithmic,"x",1,0.5f},
  {72,"COMP ATTACK",0.2f,100,10,Interpolation::Logarithmic,"ms",1,1},{73,"COMP RELEASE",10,1000,120,Interpolation::Logarithmic,"ms",0,10},
  {74,"COMP MAKEUP",0,12,0,Interpolation::Linear,"dB",1,0.5f},{75,"COMP MIX",0,1,0,Interpolation::Linear},{76,"COMP KEY",0,16,0,Interpolation::Discrete,"",0,1}};
 if(id>=64 && id<=76)return &master[id-64];
 static const ParameterDescriptor macros[]={
  {32,"HARMONICS",0,1,0.5f,Interpolation::Linear},{33,"TIMBRE",0,1,0.5f,Interpolation::Linear},
  {34,"MORPH",0,1,0.5f,Interpolation::Linear},{35,"DECAY",0,1,0.5f,Interpolation::Linear},{36,"COLOR",0,1,0.5f,Interpolation::Linear}};
 static const ParameterDescriptor texture[]={
{620,"MODE",0,3,0,Interpolation::Discrete,"",0,1},
{621,"POSITION",0,1,0.5f,Interpolation::Linear,"%",1,0.01f},
{622,"SIZE",0,1,0.5f,Interpolation::Linear,"%",1,0.01f},
{623,"PITCH",-48,48,0,Interpolation::Linear,"st",1,0.1f},
{624,"DENSITY",0,1,0.5f,Interpolation::Linear,"%",1,0.01f},
{625,"TEXTURE",0,1,0.5f,Interpolation::Linear,"%",1,0.01f},
{626,"DRY / WET",0,1,1,Interpolation::Linear,"%",1,0.01f},
{627,"SPREAD",0,1,0.5f,Interpolation::Linear,"%",1,0.01f},
{628,"FEEDBACK",0,1,0,Interpolation::Linear,"%",1,0.01f},
{629,"REVERB",0,1,0,Interpolation::Linear,"%",1,0.01f},
{630,"FREEZE",0,1,0,Interpolation::Discrete,"",0,1},
{631,"QUALITY",0,3,0,Interpolation::Discrete,"",0,1},
{632,"INPUT",0,60,1,Interpolation::Discrete,"",0,1},
{633,"TRIGGER",0,1,0,Interpolation::Discrete,"",0,1},
{634,"GATE",0,1,0,Interpolation::Discrete,"",0,1}};
 if(id>=620 && id<635)return &texture[id-620];
 static const ParameterDescriptor resonator[]={
 {600,"MODEL",0,2,0,Interpolation::Discrete,"",0,1},
 {601,"POLYPHONY",0,2,2,Interpolation::Discrete,"",0,1},
 {602,"STRUCTURE",0,0.9995f,0.5f,Interpolation::Linear,"%",1,0.01f},
 {603,"BRIGHTNESS",0,1,0.5f,Interpolation::Linear},
 {604,"DAMPING",0,1,0.5f,Interpolation::Linear},
 {605,"POSITION",0,1,0.5f,Interpolation::Linear},
 {606,"FM",-48,48,0,Interpolation::Linear,"st",2,0.1f},
 {607,"TRANSPOSE",0,60,0,Interpolation::Discrete,"st",0,1}};
 if(id>=600 && id<608)return &resonator[id-600];
 static const ParameterDescriptor sampler[]={
 {80,"SAMPLE SPEED",0.125f,8,1,Interpolation::Logarithmic,"x",2,0.02f},{81,"START",0,0.9999f,0,Interpolation::Linear,"%",1,0.005f,ApplyNextTrigger},{82,"END",0.0001f,1,1,Interpolation::Linear,"%",1,0.005f,ApplyNextTrigger},
 {83,"EDGE FADE",0,100,2,Interpolation::Linear,"ms",1,1},{84,"LOOP XFADE",0,100,4,Interpolation::Linear,"ms",1,1},{85,"ATTACK",0,2000,0,Interpolation::Linear,"ms",0,5},{86,"RELEASE",0,4000,8,Interpolation::Linear,"ms",0,5}};
 static const ParameterDescriptor track_compressor[]={
 {87,"TRACK THRESH",0.01f,1,0.5f,Interpolation::Logarithmic,"%",0,0.02f},{88,"TRACK RATIO",1,20,4,Interpolation::Logarithmic,"x",1,0.5f},
 {89,"TRACK ATTACK",0.2f,100,10,Interpolation::Logarithmic,"ms",1,1},{90,"TRACK RELEASE",10,1000,120,Interpolation::Logarithmic,"ms",0,10},
 {91,"TRACK MAKEUP",0,12,0,Interpolation::Linear,"dB",1,0.5f},{92,"TRACK COMP MIX",0,1,0,Interpolation::Linear},{93,"TRACK COMP KEY",0,16,0,Interpolation::Discrete,"",0,1}};
 static const ParameterDescriptor inserts[]={
 {94,"FX1 TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{95,"FX1 A",0,1,0.5f,Interpolation::Linear},{96,"FX1 B",0,1,0.25f,Interpolation::Linear},{97,"FX1 MIX",0,1,1,Interpolation::Linear},
 {98,"FX2 TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{99,"FX2 A",0,1,0.5f,Interpolation::Linear},{100,"FX2 B",0,1,0.25f,Interpolation::Linear},{101,"FX2 MIX",0,1,1,Interpolation::Linear},{102,"FX1 ENABLE",0,1,1,Interpolation::Discrete,"",0,1},{103,"FX2 ENABLE",0,1,1,Interpolation::Discrete,"",0,1}};
 static const ParameterDescriptor daisy_adsr[]={{104,"DAISY ATTACK",0.001f,4,0.005f,Interpolation::Logarithmic,"s",3,0.005f},{105,"DAISY DECAY",0.001f,4,0.12f,Interpolation::Logarithmic,"s",3,0.005f},{106,"DAISY SUSTAIN",0,1,0.55f,Interpolation::Linear,"",2,0.01f},{107,"DAISY RELEASE",0.001f,4,0.12f,Interpolation::Logarithmic,"s",3,0.005f}};if(id>=104 && id<=107)return &daisy_adsr[id-104];
  if(id>=94 && id<=103)return &inserts[id-94];
 static const ParameterDescriptor group_inserts[]={{384,"GROUP A FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{385,"GROUP A FX1 A",0,1,0.5f,Interpolation::Linear},{386,"GROUP A FX1 B",0,1,0.25f,Interpolation::Linear},{387,"GROUP A FX1 MIX",0,1,1.0f,Interpolation::Linear},{388,"GROUP B FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{389,"GROUP B FX1 A",0,1,0.5f,Interpolation::Linear},{390,"GROUP B FX1 B",0,1,0.25f,Interpolation::Linear},{391,"GROUP B FX1 MIX",0,1,1.0f,Interpolation::Linear},{392,"GROUP C FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{393,"GROUP C FX1 A",0,1,0.5f,Interpolation::Linear},{394,"GROUP C FX1 B",0,1,0.25f,Interpolation::Linear},{395,"GROUP C FX1 MIX",0,1,1.0f,Interpolation::Linear},{396,"GROUP D FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{397,"GROUP D FX1 A",0,1,0.5f,Interpolation::Linear},{398,"GROUP D FX1 B",0,1,0.25f,Interpolation::Linear},{399,"GROUP D FX1 MIX",0,1,1.0f,Interpolation::Linear},{400,"GROUP E FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{401,"GROUP E FX1 A",0,1,0.5f,Interpolation::Linear},{402,"GROUP E FX1 B",0,1,0.25f,Interpolation::Linear},{403,"GROUP E FX1 MIX",0,1,1.0f,Interpolation::Linear},{404,"GROUP F FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{405,"GROUP F FX1 A",0,1,0.5f,Interpolation::Linear},{406,"GROUP F FX1 B",0,1,0.25f,Interpolation::Linear},{407,"GROUP F FX1 MIX",0,1,1.0f,Interpolation::Linear},{408,"GROUP G FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{409,"GROUP G FX1 A",0,1,0.5f,Interpolation::Linear},{410,"GROUP G FX1 B",0,1,0.25f,Interpolation::Linear},{411,"GROUP G FX1 MIX",0,1,1.0f,Interpolation::Linear},{412,"GROUP H FX1 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{413,"GROUP H FX1 A",0,1,0.5f,Interpolation::Linear},{414,"GROUP H FX1 B",0,1,0.25f,Interpolation::Linear},{415,"GROUP H FX1 MIX",0,1,1.0f,Interpolation::Linear},{416,"GROUP A FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{417,"GROUP A FX2 A",0,1,0.5f,Interpolation::Linear},{418,"GROUP A FX2 B",0,1,0.25f,Interpolation::Linear},{419,"GROUP A FX2 MIX",0,1,1.0f,Interpolation::Linear},{420,"GROUP B FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{421,"GROUP B FX2 A",0,1,0.5f,Interpolation::Linear},{422,"GROUP B FX2 B",0,1,0.25f,Interpolation::Linear},{423,"GROUP B FX2 MIX",0,1,1.0f,Interpolation::Linear},{424,"GROUP C FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{425,"GROUP C FX2 A",0,1,0.5f,Interpolation::Linear},{426,"GROUP C FX2 B",0,1,0.25f,Interpolation::Linear},{427,"GROUP C FX2 MIX",0,1,1.0f,Interpolation::Linear},{428,"GROUP D FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{429,"GROUP D FX2 A",0,1,0.5f,Interpolation::Linear},{430,"GROUP D FX2 B",0,1,0.25f,Interpolation::Linear},{431,"GROUP D FX2 MIX",0,1,1.0f,Interpolation::Linear},{432,"GROUP E FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{433,"GROUP E FX2 A",0,1,0.5f,Interpolation::Linear},{434,"GROUP E FX2 B",0,1,0.25f,Interpolation::Linear},{435,"GROUP E FX2 MIX",0,1,1.0f,Interpolation::Linear},{436,"GROUP F FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{437,"GROUP F FX2 A",0,1,0.5f,Interpolation::Linear},{438,"GROUP F FX2 B",0,1,0.25f,Interpolation::Linear},{439,"GROUP F FX2 MIX",0,1,1.0f,Interpolation::Linear},{440,"GROUP G FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{441,"GROUP G FX2 A",0,1,0.5f,Interpolation::Linear},{442,"GROUP G FX2 B",0,1,0.25f,Interpolation::Linear},{443,"GROUP G FX2 MIX",0,1,1.0f,Interpolation::Linear},{444,"GROUP H FX2 TYPE",0,float(kFxCount-1),0.0f,Interpolation::Discrete,"",0,1},{445,"GROUP H FX2 A",0,1,0.5f,Interpolation::Linear},{446,"GROUP H FX2 B",0,1,0.25f,Interpolation::Linear},{447,"GROUP H FX2 MIX",0,1,1.0f,Interpolation::Linear}};
 if(id>=384 && id<448)return &group_inserts[id-384];
 static const ParameterDescriptor group_sends[]={{448,"GROUP A DELAY SEND",0,1,0,Interpolation::Linear},{449,"GROUP A REVERB SEND",0,1,0,Interpolation::Linear},{450,"GROUP B DELAY SEND",0,1,0,Interpolation::Linear},{451,"GROUP B REVERB SEND",0,1,0,Interpolation::Linear},{452,"GROUP C DELAY SEND",0,1,0,Interpolation::Linear},{453,"GROUP C REVERB SEND",0,1,0,Interpolation::Linear},{454,"GROUP D DELAY SEND",0,1,0,Interpolation::Linear},{455,"GROUP D REVERB SEND",0,1,0,Interpolation::Linear},{456,"GROUP E DELAY SEND",0,1,0,Interpolation::Linear},{457,"GROUP E REVERB SEND",0,1,0,Interpolation::Linear},{458,"GROUP F DELAY SEND",0,1,0,Interpolation::Linear},{459,"GROUP F REVERB SEND",0,1,0,Interpolation::Linear},{460,"GROUP G DELAY SEND",0,1,0,Interpolation::Linear},{461,"GROUP G REVERB SEND",0,1,0,Interpolation::Linear},{462,"GROUP H DELAY SEND",0,1,0,Interpolation::Linear},{463,"GROUP H REVERB SEND",0,1,0,Interpolation::Linear}};
 if(id>=448 && id<464)return &group_sends[id-448];
 static const ParameterDescriptor group_parallel[]={{464,"GROUP A PARALLEL",0,1,0,Interpolation::Linear},{465,"GROUP B PARALLEL",0,1,0,Interpolation::Linear},{466,"GROUP C PARALLEL",0,1,0,Interpolation::Linear},{467,"GROUP D PARALLEL",0,1,0,Interpolation::Linear},{468,"GROUP E PARALLEL",0,1,0,Interpolation::Linear},{469,"GROUP F PARALLEL",0,1,0,Interpolation::Linear},{470,"GROUP G PARALLEL",0,1,0,Interpolation::Linear},{471,"GROUP H PARALLEL",0,1,0,Interpolation::Linear}};
 if(id>=464 && id<472)return &group_parallel[id-464];
 static const ParameterDescriptor live_fx[]={{472,"LIVE FX TYPE",0,13,0,Interpolation::Discrete,"",0,1},{473,"LIVE FX AMOUNT",0,1,0.5f,Interpolation::Linear}};
 if(id>=472 && id<474)return &live_fx[id-472];
 static const ParameterDescriptor pad_inserts[]={{320,"PAD 01 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{321,"PAD 01 FX A",0,1,0.5f,Interpolation::Linear},{322,"PAD 01 FX B",0,1,0.25f,Interpolation::Linear},{323,"PAD 01 FX MIX",0,1,1,Interpolation::Linear},{324,"PAD 02 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{325,"PAD 02 FX A",0,1,0.5f,Interpolation::Linear},{326,"PAD 02 FX B",0,1,0.25f,Interpolation::Linear},{327,"PAD 02 FX MIX",0,1,1,Interpolation::Linear},{328,"PAD 03 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{329,"PAD 03 FX A",0,1,0.5f,Interpolation::Linear},{330,"PAD 03 FX B",0,1,0.25f,Interpolation::Linear},{331,"PAD 03 FX MIX",0,1,1,Interpolation::Linear},{332,"PAD 04 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{333,"PAD 04 FX A",0,1,0.5f,Interpolation::Linear},{334,"PAD 04 FX B",0,1,0.25f,Interpolation::Linear},{335,"PAD 04 FX MIX",0,1,1,Interpolation::Linear},{336,"PAD 05 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{337,"PAD 05 FX A",0,1,0.5f,Interpolation::Linear},{338,"PAD 05 FX B",0,1,0.25f,Interpolation::Linear},{339,"PAD 05 FX MIX",0,1,1,Interpolation::Linear},{340,"PAD 06 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{341,"PAD 06 FX A",0,1,0.5f,Interpolation::Linear},{342,"PAD 06 FX B",0,1,0.25f,Interpolation::Linear},{343,"PAD 06 FX MIX",0,1,1,Interpolation::Linear},{344,"PAD 07 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{345,"PAD 07 FX A",0,1,0.5f,Interpolation::Linear},{346,"PAD 07 FX B",0,1,0.25f,Interpolation::Linear},{347,"PAD 07 FX MIX",0,1,1,Interpolation::Linear},{348,"PAD 08 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{349,"PAD 08 FX A",0,1,0.5f,Interpolation::Linear},{350,"PAD 08 FX B",0,1,0.25f,Interpolation::Linear},{351,"PAD 08 FX MIX",0,1,1,Interpolation::Linear},{352,"PAD 09 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{353,"PAD 09 FX A",0,1,0.5f,Interpolation::Linear},{354,"PAD 09 FX B",0,1,0.25f,Interpolation::Linear},{355,"PAD 09 FX MIX",0,1,1,Interpolation::Linear},{356,"PAD 10 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{357,"PAD 10 FX A",0,1,0.5f,Interpolation::Linear},{358,"PAD 10 FX B",0,1,0.25f,Interpolation::Linear},{359,"PAD 10 FX MIX",0,1,1,Interpolation::Linear},{360,"PAD 11 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{361,"PAD 11 FX A",0,1,0.5f,Interpolation::Linear},{362,"PAD 11 FX B",0,1,0.25f,Interpolation::Linear},{363,"PAD 11 FX MIX",0,1,1,Interpolation::Linear},{364,"PAD 12 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{365,"PAD 12 FX A",0,1,0.5f,Interpolation::Linear},{366,"PAD 12 FX B",0,1,0.25f,Interpolation::Linear},{367,"PAD 12 FX MIX",0,1,1,Interpolation::Linear},{368,"PAD 13 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{369,"PAD 13 FX A",0,1,0.5f,Interpolation::Linear},{370,"PAD 13 FX B",0,1,0.25f,Interpolation::Linear},{371,"PAD 13 FX MIX",0,1,1,Interpolation::Linear},{372,"PAD 14 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{373,"PAD 14 FX A",0,1,0.5f,Interpolation::Linear},{374,"PAD 14 FX B",0,1,0.25f,Interpolation::Linear},{375,"PAD 14 FX MIX",0,1,1,Interpolation::Linear},{376,"PAD 15 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{377,"PAD 15 FX A",0,1,0.5f,Interpolation::Linear},{378,"PAD 15 FX B",0,1,0.25f,Interpolation::Linear},{379,"PAD 15 FX MIX",0,1,1,Interpolation::Linear},{380,"PAD 16 FX TYPE",0,float(kFxCount-1),0,Interpolation::Discrete,"",0,1},{381,"PAD 16 FX A",0,1,0.5f,Interpolation::Linear},{382,"PAD 16 FX B",0,1,0.25f,Interpolation::Linear},{383,"PAD 16 FX MIX",0,1,1,Interpolation::Linear}};
 if(id>=320 && id<384)return &pad_inserts[id-320];
 static const ParameterDescriptor pad_mix[]={{474,"PAD 01 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{475,"PAD 01 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{476,"PAD 01 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{477,"PAD 01 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{478,"PAD 01 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{479,"PAD 02 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{480,"PAD 02 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{481,"PAD 02 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{482,"PAD 02 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{483,"PAD 02 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{484,"PAD 03 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{485,"PAD 03 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{486,"PAD 03 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{487,"PAD 03 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{488,"PAD 03 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{489,"PAD 04 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{490,"PAD 04 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{491,"PAD 04 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{492,"PAD 04 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{493,"PAD 04 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{494,"PAD 05 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{495,"PAD 05 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{496,"PAD 05 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{497,"PAD 05 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{498,"PAD 05 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{499,"PAD 06 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{500,"PAD 06 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{501,"PAD 06 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{502,"PAD 06 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{503,"PAD 06 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{504,"PAD 07 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{505,"PAD 07 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{506,"PAD 07 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{507,"PAD 07 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{508,"PAD 07 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{509,"PAD 08 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{510,"PAD 08 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{511,"PAD 08 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{512,"PAD 08 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{513,"PAD 08 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{514,"PAD 09 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{515,"PAD 09 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{516,"PAD 09 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{517,"PAD 09 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{518,"PAD 09 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{519,"PAD 10 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{520,"PAD 10 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{521,"PAD 10 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{522,"PAD 10 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{523,"PAD 10 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{524,"PAD 11 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{525,"PAD 11 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{526,"PAD 11 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{527,"PAD 11 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{528,"PAD 11 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{529,"PAD 12 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{530,"PAD 12 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{531,"PAD 12 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{532,"PAD 12 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{533,"PAD 12 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{534,"PAD 13 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{535,"PAD 13 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{536,"PAD 13 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{537,"PAD 13 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{538,"PAD 13 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{539,"PAD 14 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{540,"PAD 14 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{541,"PAD 14 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{542,"PAD 14 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{543,"PAD 14 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{544,"PAD 15 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{545,"PAD 15 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{546,"PAD 15 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{547,"PAD 15 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{548,"PAD 15 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{549,"PAD 16 LEVEL",0,1,1,Interpolation::Linear,"%",0,0.02f},{550,"PAD 16 PAN",-1,1,0,Interpolation::Linear,"%",0,0.04f},{551,"PAD 16 FILTER",0,1,1,Interpolation::Linear,"%",0,0.02f},{552,"PAD 16 DELAY SEND",0,1,0,Interpolation::Linear,"%",0,0.02f},{553,"PAD 16 REVERB SEND",0,1,0,Interpolation::Linear,"%",0,0.02f}};
 if(id>=474 && id<554)return &pad_mix[id-474];
 static const ParameterDescriptor expression[]={{260,"PITCH BEND",0,16383,8192,Interpolation::Linear,"",0,128},{261,"PRESSURE",0,127,0,Interpolation::Linear,"",0,1}};if(id>=260 && id<=261)return &expression[id-260];
 if(id>=87 && id<=93)return &track_compressor[id-87];
 if(id>=80 && id<=86)return &sampler[id-80];
 static const ParameterDescriptor cc={128,"MIDI CC",0,127,0,Interpolation::Linear,"",0,1};if(id>=128 && id<256)return &cc;
 static const ParameterDescriptor nrpn[]={{256,"MIDI SLOT 1",0,16383,0,Interpolation::Linear,"",0,1},{257,"MIDI SLOT 2",0,16383,0,Interpolation::Linear,"",0,1},{258,"MIDI SLOT 3",0,16383,0,Interpolation::Linear,"",0,1},{259,"MIDI SLOT 4",0,16383,0,Interpolation::Linear,"",0,1}};if(id>=256 && id<260)return &nrpn[id-256];
 if(id>=32 && id<=36)return &macros[id-32];
 return nullptr;
}
inline bool valid_parameter(uint16_t id,float value) { const auto* p=parameter_descriptor(id); return p && value>=p->minimum && value<=p->maximum; }
inline float interpolate_parameter(uint16_t id,float a,float b,float mix) {
 if(mix<0) mix=0;
 if(mix>1) mix=1;
 const auto* p=parameter_descriptor(id); if(!p) return a;
 if(p->interpolation==Interpolation::Discrete) return mix<0.5f?a:b;
 if(p->interpolation==Interpolation::Logarithmic && a>0 && b>0) return expf(logf(a)+(logf(b)-logf(a))*mix);
 return a+(b-a)*mix;
}
inline float clamp_parameter(uint16_t id,float v){const auto* d=parameter_descriptor(id);if(!d)return 0;if(v<d->minimum)v=d->minimum;if(v>d->maximum)v=d->maximum;return ((id>=128 && id<=261) || d->interpolation==Interpolation::Discrete)?floorf(v+0.5f):v;}
inline constexpr uint16_t parameter_at(unsigned index){if(index>=441)return uint16_t(11+index-441);if(index>=426)return uint16_t(620+index-426);if(index>=418)return uint16_t(600+index-418);if(index>=338)return uint16_t(474+index-338);if(index>=336)return uint16_t(472+index-336);if(index>=328)return uint16_t(464+index-328);if(index>=312)return uint16_t(448+index-312);if(index>=248)return uint16_t(384+index-248);if(index>=184)return uint16_t(320+index-184);if(index>=176)return uint16_t(94+index-176);if(index>=174)return uint16_t(260+index-174);if(index>=170)return uint16_t(256+index-170);if(index>=163)return uint16_t(87+index-163);if(index>=156)return uint16_t(70+index-156);if(index==155)return 10;if(index>=152)return uint16_t(67+index-152);if(index>=145)return uint16_t(80+(index-145)%7);return index<9?uint16_t(index+1):index<14?uint16_t(index+23):index<17?uint16_t(index+50):uint16_t(128+(index-17)%128);}
// FX ENABLE ids (102/103) are not morph targets: their index is the
// out-of-range sentinel kMorphParameters, and morph readers must guard.
inline unsigned parameter_index(uint16_t id){if(id==102 || id==103 || (id>=104 && id<=107))return 443;if(id==11 || id==12)return 441+id-11;if(id>=620 && id<635)return 426+id-620;if(id>=600 && id<608)return 418+id-600;if(id>=474 && id<554)return 338+id-474;if(id>=472 && id<474)return 336+id-472;if(id>=464 && id<472)return 328+id-464;if(id>=448 && id<464)return 312+id-448;if(id>=384 && id<448)return 248+id-384;if(id>=320 && id<384)return 184+id-320;if(id>=94 && id<=101)return 176+id-94;if(id>=260 && id<=261)return 174+id-260;if(id>=256 && id<260)return 170+id-256;if(id>=87 && id<=93)return 163+id-87;if(id>=70 && id<=76)return 156+id-70;if(id==10)return 155;if(id>=67 && id<=69)return 152+id-67;if(id>=80 && id<=86)return 145+id-80;return id<=9?id-1:id<=36?id-23:id<=66?id-50:id-128+17;}
inline uint16_t group_parallel_id(unsigned group){return uint16_t(464+group);}
inline uint16_t group_send_id(unsigned group,unsigned bus){return uint16_t(448+group*2+bus);}
inline uint16_t group_fx_id(unsigned group,unsigned field){return uint16_t(384+(field/4)*32+group*4+(field%4));}
// These locks are resolved by the bus and master passes. They never
// change the sound of a pad or the targets of a kit's channel strip.
inline bool bus_or_master_parameter(unsigned id){
 return (id>=64 && id<=76) || (id>=384 && id<=473);
}
inline unsigned group_fx_group(uint16_t id){return ((id-384)%32)/4;}
inline unsigned group_fx_field(uint16_t id){return ((id-384)/32)*4+(id-384)%4;}
enum class LayerMode:uint8_t { Replace,Add,Multiply };
enum class MacroCurve:uint8_t { Linear,Slow,Fast,Smooth };
enum class ModSource:uint8_t { Macro,Lfo,Pressure,Envelope,Velocity };
inline const char* mod_source_name(ModSource source){static const char* names[]={"Macro","LFO","Pressure","Envelope","Velocity"};return names[unsigned(source)<=unsigned(ModSource::Velocity)?unsigned(source):0];}
constexpr unsigned kMacroRoutes=16;
inline float macro_curve(float value,MacroCurve curve){float x=value<0?0:value>1?1:value;switch(curve){case MacroCurve::Slow:return x*x;case MacroCurve::Fast:return x*(2-x);case MacroCurve::Smooth:return x*x*(3-2*x);default:return x;}}
constexpr unsigned kAutomationSteps=256;
struct AutomationLane {bool enabled=false;uint16_t parameter=3;uint16_t length=16;LayerMode mode=LayerMode::Replace;float values[kAutomationSteps]{};};
struct MacroRoute {bool enabled=false;uint16_t parameter=3,tracks=0xffff;float low=0,high=1;LayerMode mode=LayerMode::Replace;MacroCurve curve=MacroCurve::Linear;ModSource source=ModSource::Macro;};
struct MacroState {bool active=false;float value=0;MacroRoute routes[kMacroRoutes]{};};
inline bool valid_layer(uint16_t id,LayerMode mode,float v){const auto* d=parameter_descriptor(id);if(!d || unsigned(mode)>2)return false;return mode==LayerMode::Replace?valid_parameter(id,v):mode==LayerMode::Multiply?v>=0 && v<=2:v>=-(d->maximum-d->minimum) && v<=d->maximum-d->minimum;}

inline uint16_t modulation_parameter_id(unsigned i,bool sync){const uint16_t ids[]={3,uint16_t(sync?12:8),7,9,11,2,1,5};return i<8?ids[i]:0;}
constexpr unsigned kTrackParameters=8;
inline uint16_t track_parameter_id(unsigned i) { return uint16_t(i+1); }
constexpr unsigned kMorphParameters=443;
inline uint16_t kit_mix_parameter_id(unsigned pad,unsigned field){return uint16_t(474+pad*5+field);}
// Engine-specific slots are excluded from common Morph serialization/resolution.
inline bool morph_common_parameter(uint16_t id){return !(id>=32 && id<=36) && !(id>=80 && id<=86) && !(id>=104 && id<=107) && !(id>=600 && id<608) && !(id>=620 && id<635 && id!=632);}

constexpr unsigned kCommonMorphParameters=409;
inline constexpr uint16_t morph_parameter_at(unsigned i){return i<9?parameter_at(i):i<140?parameter_at(i+5):i<406?parameter_at(i+12):i==406?632:i<409?uint16_t(11+i-407):0;}
// The serialized row order is also the source of the inverse lookup.
struct MorphRows {
 uint16_t index[635]{};
 constexpr MorphRows(){
  for(auto& row:index)row=kCommonMorphParameters;
  for(unsigned row=0;row<kCommonMorphParameters;++row)index[morph_parameter_at(row)]=uint16_t(row);
 }
};
inline constexpr MorphRows kMorphRows{};
inline constexpr unsigned morph_index(uint16_t id){
 return id<sizeof(kMorphRows.index)/sizeof(kMorphRows.index[0])?kMorphRows.index[id]:kCommonMorphParameters;
}

}
