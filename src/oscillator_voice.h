#pragma once
#include "alloc_policy.h"
#include "acid_ladder.h"
#include "daisy_synth.h"
#include "fm6_voice.h"
#include "instrument_types.h"
#include "polyblep_saw.h"
#include "virtual_analog_voice.h"
#include "Synthesis/fm2.h"

namespace groove {
// A physical voice renders one oscillator model. The main, poly and Layer
// paths all use this storage. Per-engine patch and render-ahead checkpoint
// lifetimes are independent of this slot.
class OscillatorVoice {
 Instrument model_=Instrument::Empty;
 struct Acid {PolyBlepSaw source;AcidLadder filter;};
public:
 union {
  PolyBlepSaw saw;
  Acid acid;
  DaisySynth daisy;
  VirtualAnalogVoice dual;
  daisysp::Fm2 fm2;
  Fm6Voice fm6;
 };
 OscillatorVoice(){}
 OscillatorVoice(const OscillatorVoice&)=delete;
 OscillatorVoice& operator=(const OscillatorVoice&)=delete;
 ~OscillatorVoice(){if(model_==Instrument::Fm6)fm6.~Fm6Voice();}
 void select(Instrument selected,unsigned rate,VirtualAnalogTriggerBank& bank){
  if(selected==model_)return;
  if(model_==Instrument::Fm6)fm6.~Fm6Voice();
  model_=selected;
  switch(selected){
  case Instrument::Acid:new (&acid) Acid();acid.source.init(float(rate));acid.filter.init(rate);break;
  case Instrument::PolySaw:new (&saw) PolyBlepSaw();saw.init(float(rate));break;
  case Instrument::DaisySynth:new (&daisy) DaisySynth();daisy.init(rate);break;
  case Instrument::VirtualAnalog:new (&dual) VirtualAnalogVoice();dual.init(rate,&bank);break;
  case Instrument::FM:new (&fm2) daisysp::Fm2();fm2.Init(float(rate));break;
  case Instrument::Fm6:new (&fm6) Fm6Voice();fm6.init(rate);break;
  default:model_=Instrument::Empty;break;
  }
 }
 void pitch(float hz,float note){
  saw_pitch(hz);
  if(model_==Instrument::DaisySynth)daisy.set_note_float(note);
 }
 void saw_pitch(float hz){
  if(model_==Instrument::PolySaw)saw.set_frequency(hz);
  if(model_==Instrument::Acid)acid.source.set_frequency(hz);
 }
 void reset_saw(){
  if(model_==Instrument::PolySaw)saw.reset();
  if(model_==Instrument::Acid)acid.source.reset();
 }
 void release_daisy(){if(model_==Instrument::DaisySynth)daisy.note_off();}
 void hold_daisy(){if(model_==Instrument::DaisySynth)daisy.hold();}
 void daisy_adsr(float a,float d,float s,float r){if(model_==Instrument::DaisySynth)daisy.set_adsr(a,d,s,r);}
};
}
