#include "drum_gm.h"
#include "engine.h"
#include "alloc_policy.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
bool Engine::unmodulated_track(unsigned t){
 if(scene_blend_.includes(t) || track(t).mod_routes.count || project_->morph_enabled || gesture_overlay_.morph_active || gesture_overlay_.count || control_all_)return false;
 for(unsigned i=0;i<8;++i)if(project_->macros[i].active || gesture_overlay_.macro_active[i])return false;
 const auto& r=runtime_[t];for(const auto& lock:r.active_locks)if(lock.enabled)return false;
 if(r.automation_live)for(const auto& lane:track(t).automation)if(lane.enabled)return false;
 return true;
}
void Engine::resolve_voice_bank(unsigned t,Instrument engine,const float* bases,float* values,const SoundModRoutes* routes){
 auto& r=runtime_[t];const auto& state=track(t);uint32_t destinations=0;
 const bool have_bases=resolve_unlayered_engine(*project_,state,t,engine,r.active_locks,r.automation_live,&gesture_overlay_,r.pattern,control_all_,control_all_id_,bases,values,0,0,engine==Instrument::Wavetable?&destinations:nullptr,routes);
 if(have_bases && !destinations)return;
 ModRuntime mod=mod_runtime(t);const auto& table=engine_descriptor(unsigned(engine))->parameters;
 for(unsigned i=0;i<table.count;++i){
  if(have_bases && !(destinations&(uint32_t(1)<<i)))continue;
  unsigned offset=table.declarations[i].offset;values[offset]=resolve_target_value(*project_,state,t,engine_target(engine,i),bases[offset],r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod,routes).value;}
}
void Engine::release_native(unsigned t){
 const unsigned mask=1u<<t;
 native_budget_.release(t);
 native_retry_sample_[t]=0;
 __atomic_fetch_and(&native_active_,~mask,__ATOMIC_RELEASE);
 const unsigned refused=__atomic_fetch_and(&native_refused_,~mask,__ATOMIC_RELEASE);
 if((refused&mask) && layer_failure_[t]==uint8_t(LayerReason::Cost))layer_failure_[t]=0;
}
bool Engine::admit_native(unsigned t,Instrument engine,const float* values){
 const unsigned mask=1u<<t;
 const bool held=native_budget_.held(t);
 const bool refused=(__atomic_load_n(&native_refused_,__ATOMIC_RELAXED)&mask)!=0;
 if(!native_budget_.admit(t,engine_native_cost(engine,values))){
  native_retry_sample_[t]=sample_count_+48;
  layer_failure_[t]=uint8_t(LayerReason::Cost);
  if(!refused){
   voice_issue(t,held?VoiceIssue::NativeChange:VoiceIssue::Native,true);
   __atomic_fetch_or(&native_refused_,mask,__ATOMIC_RELEASE);
  }
  return false;
 }
 for(unsigned i=0;i<(engine==Instrument::Texture?15u:8u);++i)native_values_[t][i]=values[i];
 layer_failure_[t]=0;
 if(refused)__atomic_fetch_and(&native_refused_,~mask,__ATOMIC_RELEASE);
 if(!held)__atomic_fetch_or(&native_active_,mask,__ATOMIC_RELEASE);
 return true;
}
// Keep the insert DSP in one function so normal playback can tail-call it
// without saving the profiling scopes across the effect's inner loop.
static __attribute__((noinline)) void render_insert(TrackInsertSlot& effect,float& l,float& r,
 unsigned type,float a,float b,float wet,float ext_l,float ext_r){
 effect.process(l,r,type,a,b,wet,ext_l,ext_r);
}
static __attribute__((noinline)) void timed_insert(DspProfile& profile,TrackInsertSlot& effect,
 float& l,float& r,unsigned type,float a,float b,float wet,float ext_l,float ext_r,unsigned path){
 auto insert_time=profile.insert_time(path);
 DspTimingScope timer(profile,DspProfile::fx(path,type));
 // Measure the same specialized processors as the uninstrumented
 // track and pad paths. Both scopes still enclose every wet sample.
 if(path<2 && effect.process_common(l,r,type,a,b,wet))return;
 if((path<2 || path==4) && effect.process_pad_modulation(l,r,type,a,b,wet))return;
 render_insert(effect,l,r,type,a,b,wet,ext_l,ext_r);
}
void Engine::process_profiled_insert(TrackInsertSlot& effect,float& l,float& r,unsigned type,
 float a,float b,float wet,float ext_l,float ext_r,unsigned path){
 // A block clock alone does not time individual inserts.
 if(dsp_profile_.timing_inserts())timed_insert(dsp_profile_,effect,l,r,type,a,b,wet,ext_l,ext_r,path);
 else render_insert(effect,l,r,type,a,b,wet,ext_l,ext_r);
}
// Dispatch the strip pair together. Neither processor changes the
// profiler mode, so a single timing check covers both slots.
void Engine::process_track_inserts(unsigned t,float& l,float& right,float ext_l,float ext_r,bool checkpoint){
 auto& r=runtime_[t];
 const bool measure=dsp_profile_.timing_inserts();
 // There are exactly two serial stages. Prefer predictable slot
 // branches over a dependent bit scan on every stereo sample.
 for(unsigned slot=0;slot<2;++slot){
  if(!(r.insert_mask&(1u<<slot)))continue;
  auto& effect=track_inserts_[t][slot];
  auto* current=r.insert_current+slot*4;
  const auto* target=r.insert_target+slot*4;
  current[0]=target[0];
  r.insert_smoothing[slot].advance<3>(current+1,target+1,checkpoint);
  const unsigned type=r.insert_type[slot];
  const float* controls=current+1;
  if(!measure && effect.process_common(l,right,type,controls[0],controls[1],current[3]))continue;
  if(is_talk(type)){
   effect.talk_pressure(r.pressure);
   if(talk_pose_[t].until>sample_count_)controls=talk_pose_[t].xy;
  }
  if(measure)timed_insert(dsp_profile_,effect,l,right,type,controls[0],controls[1],current[3],ext_l,ext_r,slot);
  else if(type>=16 && type<=18 && effect.process_pad_modulation(l,right,type,controls[0],controls[1],current[3]))continue;
  else render_insert(effect,l,right,type,controls[0],controls[1],current[3],ext_l,ext_r);
  if(!type && effect.idle()){
   r.insert_mask&=uint8_t(~(1u<<slot));
   __builtin_memcpy(current,target,4*sizeof(float));
  }
 }
}
// Keep the resident/paged Sampler path out of the 1120-byte general synth
// frame. Both paths preserve the same control prelude and profiling boundary.
inline __attribute__((always_inline)) void Engine::advance_legacy_voice(Voice& v){
 if(v.step_pitch.remaining){v.frequency=v.step_pitch.next(v.frequency);float hz=fminf(v.frequency,float(rate_)*.45f);v.oscillator.saw_pitch(hz);}
 if(v.kit_pad>=16){
  using Quad=float __attribute__((vector_size(16)));
  Quad value,target;
  __builtin_memcpy(&value,v.parameters,sizeof value);
  __builtin_memcpy(&target,v.targets,sizeof target);
  value+=(target-value)*.005f;
  __builtin_memcpy(v.parameters,&value,sizeof value);
  v.parameters[4]+=(v.targets[4]-v.parameters[4])*.005f;
 }
}
__attribute__((noinline)) void Engine::render_sampler_voice(Voice& v,float& l,float& rr){
 // On unsampled blocks neither the bin nor activity metadata is needed.
 auto sample=[&]() __attribute__((always_inline)) {
  l=rr=0;advance_legacy_voice(v);
  v.sampler.next(l,rr);l*=0.5f*v.a;rr*=0.5f*v.a;
  if(v.kit_watch_lane<2 && __atomic_load_n(&kit_watch_active_,__ATOMIC_ACQUIRE) && (__builtin_fabsf(l)>1e-9f || __builtin_fabsf(rr)>1e-9f))__atomic_add_fetch(&kit_watch_frames_[v.kit_watch_lane],1,__ATOMIC_RELEASE);
 };
 if(dsp_profile_.clock()){
  DspTimingScope timer(dsp_profile_,DspProfile::voice(unsigned(Instrument::Sampler),v.model),v.env>=.00001f);sample();
 }else sample();
}
// Render a pad in one call. A layer has already supplied its wet signal.
// Preserve the sampler timing bin, pitch slides and hit monitoring on the
// full path, and keep the sends in the original voice allocation order.
void Engine::render_kit_voice(Voice& voice,float& l,float& r,float ext_l,float ext_r,
                              float& dl,float& dr,float& rl,float& rr,bool checkpoint,bool direct){
 if(direct){
  if(dsp_profile_.clock() || voice.kit_watch_lane<2 || voice.step_pitch.remaining)
   render_sampler_voice(voice,l,r);
  else{
   voice.sampler.next(l,r);
   const float gain=0.5f*voice.a;
   l*=gain;r*=gain;
  }
 }
 const auto* target=voice.kit_insert_target;
 if(target[0]!=0 || !voice.kit_insert.idle()){
  auto* current=voice.kit_insert_current;
  voice.kit_fx_smoothing.advance<3>(current,target+1,checkpoint,kit_mix_alpha_);
  const unsigned type=unsigned(target[0]);
  if(dsp_profile_.timing_inserts())timed_insert(dsp_profile_,voice.kit_insert,l,r,type,current[0],current[1],current[2],ext_l,ext_r,4);
  else if(!voice.kit_insert.process_pad_modulation(l,r,type,current[0],current[1],current[2]))
   render_insert(voice.kit_insert,l,r,type,current[0],current[1],current[2],ext_l,ext_r);
 }
 const auto* mix=voice.kit_mix_target;
 voice.kit_mix.render(l,r,mix[2],mix[0],mix[1],mix[3],mix[4],kit_mix_alpha_,checkpoint,dl,dr,rl,rr);
}

// Plaits generates a quantum every 12 frames. Keep the other 11 reads
// out of the larger stack frame used for arbitrary synth parameter banks.
void Engine::render_plaits_voice(unsigned t,Voice& v,float& l,float& r,unsigned key){
 DspTimingScope timer(dsp_profile_,DspProfile::voice(v.instrument,v.model),v.env>=.00001f);
 l=r=0;
 // Retire any pending job left behind when the slot changed instruments.
 if(bundle_helper_ && bundle_tracking_ready_ && bundle_job_[key]>=0 && bundle_take(t,v,key,l,r))return;
 advance_legacy_voice(v);
 auto* dsp=plaits_dsp(t,v);
 if(!dsp)return;
 if(v.env<.00001f || dsp->gated()){
  dsp->stop();v.env=0;
  return;
 }
 l=r=dsp->next()*.5f*v.env;
 if(v.released)v.env*=.998f;
}

void Engine::present_chimera(AudioVisualFrame& frame){
 auto& mix=frame.chimera_mix;mix={};mix.talk=uint8_t(chimera_talk_slots(0,&mix));publish_talk_guard(mix);
 mix.last_stopped=chimera_last_stopped_;mix.last_stop_talk=chimera_last_stop_talk_;
 frame.chimera_available=chimera_slots_!=0;
 frame.chimera_live=false;
 if(!chimera_slots_)return;
 const auto selected=frame.taps.track;
 const PolyVoice* newest=nullptr;
 for(const auto& poly:poly_voices_)if(poly.owner==selected && poly.voice.env>0 &&
     poly.voice.instrument==unsigned(Instrument::Chimera) && poly.voice.shared_slot<chimera_slots_ &&
     (!newest || poly.age>=newest->age))newest=&poly;
 if(newest){
  frame.chimera_live=true;
  chimeras_[newest->voice.shared_slot].geometry(frame.chimera);
 }
 else if(track(selected).instrument==Instrument::Chimera)
  chimeras_[0].geometry(frame.chimera,chimera_model(track(selected).chimera),false);
}
// Texture streams continuously, including without a held note. Keep its
// per-sample call independent of the other synths' dispatch and stack frame.
__attribute__((noinline)) void Engine::render_texture_voice(unsigned t,Voice& v,float& l,float& rr,bool poly,unsigned voice_key){
 const unsigned variant=dsp_profile_.clock()?unsigned(v.texture_values[0])*4+unsigned(v.texture_values[11]):0;
 DspTimingScope timer(dsp_profile_,DspProfile::voice(v.instrument,variant),!poly && native_budget_.held(t),t);
 l=rr=0;
 if(bundle_helper_ && bundle_tracking_ready_ && bundle_job_[voice_key]>=0)
  bundle_forget(voice_key);
 if(!native_budget_.held(t) && sample_count_<native_retry_sample_[t])return;
 if(!textures_ || (suspended_textures_&(1u<<t)) || poly || (track(t).instrument!=Instrument::Texture && !v.sound_locked))return;
 auto& dsp=textures_[t];auto& r=runtime_[t];
 if(dsp.boundary()){const float* bases=v.sound_locked?v.texture_state.values:track(t).texture.values;
  // Reuse the complete admitted bank, including the live input bus.
  // The trigger path can hold a different bank until this boundary.
  const bool unchanged=!v.sound_locked && native_budget_.held(t) && !(native_refused_mask()&(1u<<t)) &&
    !__builtin_memcmp(bases,v.texture_values,sizeof v.texture_values) &&
    !__builtin_memcmp(bases,native_values_[t],sizeof v.texture_values) && unmodulated_track(t);
  if(!unchanged){
   if(!resolve_unlayered_engine(*project_,track(t),t,Instrument::Texture,r.active_locks,r.automation_live,&gesture_overlay_,r.pattern,control_all_,control_all_id_,bases,v.texture_values,632,12,nullptr,v.route_override())){
    const ConstTrackView state=track(t);
    ModRuntime mod=mod_runtime(t);const auto& descriptor=*engine_descriptor(unsigned(Instrument::Texture));float values[15];
    for(unsigned i=0;i<descriptor.parameters.count;++i)values[i]=resolve_target_value(*project_,state,t,engine_target(Instrument::Texture,i),bases[descriptor.parameters.declarations[i].offset],r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod,v.route_override()).value;
    descriptor.bind(descriptor.parameters,values,descriptor.parameters.count,{nullptr,nullptr,nullptr,nullptr,v.texture_values});
    v.texture_values[12]=resolve_target_value(*project_,state,t,632,bases[12],r.active_locks,unsigned(r.automation_cell),control_all_,control_all_id_,control_all_delta_,r.automation_live,&gesture_overlay_,r.pattern,nullptr,&mod,v.route_override()).value;
   }
   if(!admit_native(t,Instrument::Texture,v.texture_values)){
    if(!native_budget_.held(t))return;
    __builtin_memcpy(v.texture_values,native_values_[t],sizeof v.texture_values);
   }
  }
 }
 unsigned source=unsigned(v.texture_values[12]);
 if(source>60)source=0;
 const auto& input=texture_buses_[texture_read_bank_][source];
 dsp.next(v.texture_values,input.l,input.r,l,rr,bundle_helper_,sample_count_,&texture_inputs_,source);
 return;
}
__attribute__((noinline)) void Engine::render_non_sampler_voice(unsigned t,Voice& v,float& l,float& rr,bool poly,unsigned voice_key){
 unsigned variant=0;if(dsp_profile_.clock())variant=v.instrument==unsigned(Instrument::Resonator)?unsigned(native_values_[t][0]):v.model;
 bool native=v.instrument==unsigned(Instrument::Resonator);
 DspTimingScope timer(dsp_profile_,DspProfile::voice(v.instrument,variant),native?(!poly && native_budget_.held(t)):v.env>=.00001f,native?t:16);
 l=rr=0;
 // Unknown engines (unregistered GUID / newer schema, SPEC 2.9 fallback)
 // are silent; without this guard value 20 would fall into the generic
 // synthesizer branch below and produce sound.
 if(v.instrument==unsigned(Instrument::Layer) || v.instrument==unsigned(Instrument::Empty) || v.instrument>=unsigned(Instrument::Unknown))return;
 if(v.instrument==unsigned(Instrument::Chimera)){
  auto* dsp=chimera_dsp(v);
  if(!dsp || v.env<=0)return;
  ChimeraVoice::smooth(v.parameters,v.targets);
  const auto& runtime=runtime_[t];
  const float increment=chimera_score_increment();
  const bool early=v.score_before_step && v.score_step==runtime.step_serial+1;
  const float lead=v.voice_score?v.voice_score->lead:0;
  const float aligned=early?__builtin_fmaxf(0,lead-float(int64_t(runtime.due)-int64_t(sample_count_))*increment):-1;
  const bool update=dsp->control_due();
  ChimeraState detail;
  if(update){
   const auto state=track(t);
   detail=v.sound_locked?v.chimera_base:state.chimera;
   // Validated patch values are already final on unmodulated controls.
   const bool layered=!unmodulated_track(t) || (v.route_override() && v.route_override()->count);
   if(layered){
    const auto mod=mod_runtime(t);
    for(unsigned i=0;i<kChimeraDetailCount;++i){
     const unsigned local=kChimeraMacroCount+i;
     if(chimera_sound_attribute(local))continue;
     detail.values[i]=resolve_target_value(*project_,state,t,engine_target(Instrument::Chimera,local),
       detail.values[i],runtime.active_locks,unsigned(runtime.automation_cell),control_all_,control_all_id_,
       control_all_delta_,runtime.automation_live,&gesture_overlay_,runtime.pattern,nullptr,&mod,v.route_override()).value;
    }
   }
   // Keep the program and species that were admitted for this note. An
   // active voice cannot switch to a differently priced creature in place.
   constexpr unsigned program_index=ChimeraProgram-kChimeraMacroCount;
   constexpr unsigned species_index=ChimeraSpecies-kChimeraMacroCount;
   detail.values[program_index]=v.scene_speech?float(ChimeraSpeak):v.chimera_base.values[program_index];
   detail.values[species_index]=v.chimera_base.values[species_index];
   if(chimera_voice_mode(detail)!=ChimeraLegato)detail.values[ChimeraGlide-kChimeraMacroCount]=0;
   const unsigned route=unsigned(detail.values[ChimeraTalkOutput-kChimeraMacroCount]);
   if(route && route<=kTracks && dsp->tongue(talk_pose_[route-1].xy))talk_pose_[route-1].until=sample_count_+96;
  }
  const float initial=early?aligned:(v.off_at?lead:0);
  for(unsigned n=0;n<v.tract_count;++n){
   auto& member=chimeras_[v.tract_slots[n]];
   if(update){
    member.update_model(detail);
    if(v.tract_count>1){
     const float offset=2.f*n/(v.tract_count-1)-1;
     v.tract_pitch[n]=exp2f(offset*detail.values[ChimeraSpread-kChimeraMacroCount]/1200.f);
    }else v.tract_pitch[n]=1;
   }
   l+=member.next(v.frequency*v.tract_pitch[n],v.a,!v.released,v.parameters,update?&detail:nullptr,
                  update?v.voice_score:nullptr,initial,increment,aligned,v.targets,
                  v.off_at || v.voice_score || v.scene_speech?1:render_span_);
  }
  if(update)v.model=uint8_t(dsp->model());
  rr=l=l/v.tract_count;
  if(!dsp->active())v.env=0;
  return;
 }
 if(bundle_helper_ && bundle_take(t,v,voice_key,l,rr))return;
 if(v.instrument==unsigned(Instrument::SoundFont)){if(v.env<.00001f){v.soundfont.stop();return;}if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::SoundFont)v.soundfont_base=track(t).soundfont;float values[5];resolve_voice_bank(t,Instrument::SoundFont,v.soundfont_base.values,values,v.route_override());v.soundfont.parameters(values);}v.soundfont.next(v.frequency,!v.released,l,rr);v.env=v.soundfont.active()?1:0;return;}
 if(v.instrument==unsigned(Instrument::Additive)){if(v.env<.00001f)return;if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::Additive)v.additive_base=track(t).additive;float values[25];resolve_voice_bank(t,Instrument::Additive,v.additive_base.values,values,v.route_override());v.additive.parameters(values);}l=rr=v.additive.next(v.frequency,!v.released);v.env=v.additive.active()?1:0;return;}
 if(v.instrument==unsigned(Instrument::PhaseDist)){if(v.env<.00001f)return;if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::PhaseDist)v.phase_dist_base=track(t).phase_dist;float values[9];resolve_voice_bank(t,Instrument::PhaseDist,v.phase_dist_base.values,values,v.route_override());v.phase_dist.parameters(values);}l=rr=v.phase_dist.next(v.frequency,!v.released);v.env=v.phase_dist.active()?1:0;return;}
 if(v.instrument==unsigned(Instrument::Granular)){if(v.env<.00001f || !granular_ || v.shared_slot>=kSharedVoiceCapacity)return;auto& dsp=granular_[v.shared_slot];if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::Granular)v.granular_base=track(t).granular;float values[kGranularParameterCount];resolve_voice_bank(t,Instrument::Granular,v.granular_base.values,values,v.route_override());dsp.parameters(values);}dsp.next(v.frequency,!v.released,l,rr);v.env=dsp.active()?1:0;return;}
 if(v.instrument==unsigned(Instrument::Formant)){if(v.env<.00001f)return;if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::Formant)v.formant_base=track(t).formant;float values[9];resolve_voice_bank(t,Instrument::Formant,v.formant_base.values,values,v.route_override());v.formant.parameters(values);}l=rr=v.formant.next(v.frequency,!v.released);v.env=v.formant.active()?1:0;return;}
 if(v.instrument==unsigned(Instrument::Fm6)){
  if(v.env<=0)return;
  if((sample_count_&63)==0){if(!v.sound_locked && track(t).instrument==Instrument::Fm6)v.fm6_base=track(t).fm6;float values[21];resolve_voice_bank(t,Instrument::Fm6,v.fm6_base.values,values,v.route_override());v.oscillator.fm6.parameters(values);}
  l=rr=v.oscillator.fm6.next(v.frequency,!v.released);v.env=v.oscillator.fm6.active()?1:0;return;
 }
 if(v.instrument==unsigned(Instrument::VirtualAnalog)){
  if(v.env<=0)return;
  if((sample_count_&31)==0){auto parameter_clock=dsp_profile_.clock();unsigned parameter_start=parameter_clock?parameter_clock():0;float values[kVirtualAnalogParameterCount];bool resolved=false;
   if(!v.sound_locked && track(t).instrument==Instrument::VirtualAnalog){v.va_base=track(t).virtual_analog;auto& cached=va_resolved_[t];
    if(cached.sample==sample_count_ && cached.generation==generation_){__builtin_memcpy(values,cached.values,sizeof values);resolved=true;}
    else{auto& r=runtime_[t];if(resolve_unlayered_engine(*project_,track(t),t,Instrument::VirtualAnalog,r.active_locks,r.automation_live,&gesture_overlay_,r.pattern,control_all_,control_all_id_,v.va_base.values,values)){__builtin_memcpy(cached.values,values,sizeof values);cached.sample=sample_count_;cached.generation=generation_;resolved=true;}}
   }
   if(!resolved)resolve_voice_bank(t,Instrument::VirtualAnalog,v.va_base.values,values,v.route_override());
   v.oscillator.dual.parameters(values);if(parameter_clock)dsp_profile_.va_parameters(parameter_clock()-parameter_start);
  }
  if(!(va_helper_ && va_job_sample_[voice_key]==sample_count_ && va_helper_->take(&v,sample_count_,va_job_[voice_key],v.oscillator.dual,v.frequency,!v.released,l)))l=v.oscillator.dual.next(v.frequency,!v.released);
  rr=l;v.env=v.oscillator.dual.active()?__builtin_fmaxf(v.oscillator.dual.level(),.0001f):0;return;
 }
 if(v.instrument==unsigned(Instrument::Wavetable)){
  if(v.env<=0)return;
  if((sample_count_&31)==0){
   const auto& state=track(t);
   if(!v.sound_locked && state.instrument==Instrument::Wavetable)v.wavetable_base=state.wavetable;
   float values[kWavetableParameterCount];resolve_voice_bank(t,Instrument::Wavetable,v.wavetable_base.values,values,v.route_override());
   auto wanted=wavetable_load(values);
   // Retain the extended price through the last sample of the dry crossfade.
   if(!wanted.extended && v.wt_reserved.extended){
    if(v.wavetable.filtering())wanted.extended=wanted.oscillators;
    else {
     // An unaffordable unison resize can stay pending after the filter stops.
     // Return the old route's units even when the new count cannot fit.
     const unsigned previous=v.wt_reserved.cost();
     v.wt_reserved.extended=0;
     if(v.composite)v.layer_cost-=previous-v.wt_reserved.cost();
    }
   }
   if(wanted.extended!=v.wt_reserved.extended || wanted.oscillators!=v.wt_reserved.oscillators){
    const unsigned extra=v.composite?v.layer_cost-v.wt_reserved.cost():0;
    bool note_fits=true;
    if(v.composite && wanted.cost()>v.wt_reserved.cost()){
     const Voice* head=&v;
     for(auto& p:poly_voices_)if(p.owner==t && p.voice.composite){
      for(auto* leaf=&p.voice;leaf;leaf=leaf->layer_peer)if(leaf==head){head=&p.voice;break;}
     }
     unsigned group=extra+wanted.cost();
     for(auto* leaf=head;leaf;leaf=leaf->layer_peer)if(leaf!=&v)group+=leaf->layer_cost;
     note_fits=group<=VoiceBudget::layer_note;
    }
    if(note_fits && wavetable_gate(t,wanted,extra,&v,0,v.composite)==LayerGate::None){
     v.wt_reserved=wanted;if(v.composite)v.layer_cost=uint8_t(extra+wanted.cost());
    }else if(!v.wt_reserved.extended){
     values[WavetableWarpAmount]=values[WavetablePmAmount]=0;
    }
   }
   v.wt_unison.parameters(v.wavetable,values,v.wt_reserved.oscillators);
  }
  v.wt_unison.next(v.wavetable,v.frequency,!v.released,l,rr);v.env=v.wavetable.active()?__builtin_fmaxf(v.wavetable.level(),.0001f):0;return;
 }
 if(v.instrument==unsigned(Instrument::Resonator)){
  if(!native_budget_.held(t) && sample_count_<native_retry_sample_[t])return;
  if(!resonators_ || poly)return;
  auto& dsp=resonators_[t];
  if(dsp.boundary()){
   // Rings consumes exactly the bank reserved for this track. Compare
   // all eight raw fields against the last clamped, admitted bank. A
   // refused edit must keep retrying even if the user reverts the edit.
   const auto& bases=v.sound_locked?v.resonator_state.values:track(t).resonator.values;
   const bool unchanged=native_budget_.held(t) && !(native_refused_mask()&(1u<<t)) &&
     !v.sound_locked && !__builtin_memcmp(bases,native_values_[t],sizeof bases) && unmodulated_track(t);
   if(!unchanged){
    float values[8];
    resolve_voice_bank(t,Instrument::Resonator,bases,values,v.route_override());
    if(!admit_native(t,Instrument::Resonator,values) && !native_budget_.held(t))return;
   }
  }
  dsp.next(native_values_[t],v.pitch_bend,l,rr);return;
 }
 advance_legacy_voice(v);
   if(v.instrument>=unsigned(Instrument::WaveSequence) && v.instrument<=unsigned(Instrument::SpectralFreeze) && v.env>=0.00001f){l=rr=(v.composite?v.leaf->creative:creative_[t]).next(v.instrument,v.frequency,float(rate_),float(bpm_),v.parameters,v.creative_state,samples_,v.sample_slot,v.released,feedback_input_)*v.a*v.env;v.env*=v.released?0.998f:0.999995f;}
   else if((v.instrument==unsigned(Instrument::DaisyAnalogDrums) || v.instrument==unsigned(Instrument::DaisySyntheticDrums)) && v.env>=0.00001f){l=rr=public_drums_[t].next(sample_count_)*0.4f*v.a*v.env;if(v.released)v.env*=0.998f;}
   else if(v.instrument==unsigned(Instrument::DaisySynth)) l=rr=v.oscillator.daisy.process()*0.25f;
   else if((v.instrument==unsigned(Instrument::PolySaw) || v.instrument==unsigned(Instrument::FM) || v.instrument==unsigned(Instrument::Acid)) && v.env>=0.00001f) {
    float x=0;
    if(v.instrument==unsigned(Instrument::PolySaw)) x=v.oscillator.saw.process()*v.a;
    else if(v.instrument==unsigned(Instrument::FM)) { v.oscillator.fm2.SetFrequency(v.frequency);v.oscillator.fm2.SetRatio(fm_ratio(v.parameters[0]));v.oscillator.fm2.SetIndex(fm_index(v.parameters[1])*0.7957747f*v.env);x=v.oscillator.fm2.Process()*v.a; }
    else if(v.instrument==unsigned(Instrument::Acid)) {
     const float input=v.oscillator.acid.source.process(v.parameters[4])*v.a;
     float cutoff=acid_cutoff(v.parameters,v.acid_filter_env);
     if(v.step_accent)cutoff+=600+2500*v.acid_filter_env;
     v.acid_filter_env*=acid_filter_decay(v.parameters[3],v.step_accent,inverse_rate_);
     x=v.oscillator.acid.filter.process(input,cutoff,v.parameters[1],inverse_rate_);if(v.step_accent)x*=1.6f;
    }
    float gain=v.instrument==unsigned(Instrument::Acid)?0.125f:0.035f;
    l=rr=x*v.env*gain;if(v.released)v.env*=0.99f;else if(!poly && v.instrument!=unsigned(Instrument::Acid))v.env*=0.9994f;
   }
}
void Engine::publish_voice_visual(AudioVisualFrame& frame,unsigned t,Voice& v){
 // A reused queue slot may have held a different engine.
 frame.wavetable_map[t]={};
 for(auto& value:frame.engine_envelope[t])value=0;
 frame.voice_level_valid[t]=true;float level=0;
 switch(Instrument(v.instrument)){
 case Instrument::Formant:level=v.formant.level();v.formant.visual_envelope(frame.engine_envelope[t]);break;
 case Instrument::Granular:if(granular_ && v.shared_slot<kSharedVoiceCapacity){auto& dsp=granular_[v.shared_slot];level=dsp.level();dsp.visual_envelope(frame.engine_envelope[t]);}else frame.voice_level_valid[t]=false;break;
 case Instrument::Additive:level=v.additive.level();v.additive.visual_envelope(frame.engine_envelope[t]);break;
 case Instrument::PhaseDist:level=v.phase_dist.level();v.phase_dist.visual_envelope(frame.engine_envelope[t]);break;
 case Instrument::VirtualAnalog:level=v.oscillator.dual.level();v.oscillator.dual.visual_envelope(frame.engine_envelope[t]);break;
 case Instrument::Wavetable:
  level=v.wavetable.level();
  v.wavetable.visual_envelope(frame.engine_envelope[t]);
  frame.wavetable_map[t]=v.wavetable.visual_phase_map(v.wt_unison.primary_frequency(v.frequency));
  break;
 default:frame.voice_level_valid[t]=false;break;
 }
 frame.voice_level[t]=v.env<.00001f?0:level;
}

}
