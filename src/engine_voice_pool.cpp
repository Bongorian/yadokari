#include "drum_gm.h"
#include "engine.h"
#include "live_arp.h"
#include "alloc_policy.h"
#include "hardware_profile.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "voice_seed.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
void Engine::prepare_poly_plaits(unsigned slot){
 const unsigned bit=1u<<slot;
 if(!(plaits_reset_pending_&bit))return;
 plaits_reset_pending_&=uint16_t(~bit);
 auto& dsp=poly_plaits_[slot];
 dsp.seed(plaits_reset_seed_^(0x6a09e667u+slot*123u));
 dsp.init();
}
PlaitsVoice* Engine::plaits_dsp(unsigned t,Voice& v){
 if(v.instrument!=unsigned(Instrument::PlaitsMacro) || !plaits_)return nullptr;
 if(&v==&voices_[t])return &plaits_[t];
 return poly_plaits_ && v.shared_slot<kSharedVoiceCapacity?&poly_plaits_[v.shared_slot]:nullptr;
}
uint32_t Engine::next_event_seed(unsigned t,unsigned pitch){
 const uint64_t tick=runtime_[t].automation_tick;
 if(!event_seed_tick_valid_[t] || event_seed_tick_[t]!=tick){event_seed_tick_valid_[t]=true;event_seed_tick_[t]=tick;event_seed_entries_[t]=0;}
 for(unsigned i=0;i<event_seed_entries_[t];++i)if(event_seed_pitches_[t][i]==pitch){unsigned ordinal=event_seed_counts_[t][i]++;return note_event_seed(project_->random_seed,t,tick,pitch,ordinal);}
 if(event_seed_entries_[t]<16){event_seed_pitches_[t][event_seed_entries_[t]]=uint8_t(pitch);event_seed_counts_[t][event_seed_entries_[t]]=1;++event_seed_entries_[t];return note_event_seed(project_->random_seed,t,tick,pitch,0);}
 return note_event_seed(project_->random_seed,t,tick,pitch,event_seed_entries_[t]);
}
unsigned Engine::oldest_shared(VoiceResource resource,unsigned owner,const Voice* protect,uint32_t excluded)const{
 unsigned chosen=kPolyVoiceCapacity;
 const uint32_t eligible=owner<kTracks?poly_track_mask_[owner]:poly_active_;
 for(uint32_t mask=eligible&~excluded;mask;mask&=mask-1){
  const unsigned i=unsigned(__builtin_ctz(mask));
  const auto& p=poly_voices_[i];
  if(
     engine_voice_resource(p.voice.instrument)!=resource || p.pending || p.voice.composite || p.voice.midi_note || &p.voice==protect)continue;
  if(chosen==kPolyVoiceCapacity){chosen=i;continue;}
  const auto& previous=poly_voices_[chosen];
  if((p.voice.released && !previous.voice.released) || (p.voice.released==previous.voice.released && p.age<previous.age))chosen=i;
 }
 return chosen;
}
// Reserve complete 24-frame Pi 5 blocks from DSPTEST 10004. The measured
// one-tract peak was 385 us. TALK's 16-track sweep peaked at 334 us;
// charging 22 us per slot includes its share of the test carrier and mixer.
unsigned Engine::chimera_talk_slots(uint32_t victims,ChimeraMix* detail)const{
 unsigned talk=0;
 for(unsigned t=0;t<kTracks;++t){
  const auto& r=runtime_[t];
  if(track_views_.at(r.pattern,t).frozen_asset<kSampleAssets)continue;
  for(unsigned s=0;s<2;++s){
   const unsigned type=(project_->tracks[t].insert_disabled&(1u<<s))?0:unsigned(r.insert_target[4*s]);
   if(r.insert[s].reserves_talk(type)){++talk;if(detail)detail->track_slots|=uint32_t(1)<<(2*t+s);}
  }
 }
 for(unsigned g=0;g<8;++g)for(unsigned s=0;s<2;++s)
  if(group_inserts_[g][s].reserves_talk(unsigned(group_fx_target_[g][4*s]))){++talk;if(detail)detail->group_slots|=uint16_t(1u<<(2*g+s));}
 for(unsigned i=0;i<kPolyVoiceCapacity;++i){
  const auto& p=poly_voices_[i];
  if(p.owner>=kTracks || (victims&(uint32_t(1)<<i)))continue;
  const auto& v=p.voice;
  if(detail && v.instrument==unsigned(Instrument::Chimera)){detail->layer=v.composite;detail->owner=p.owner;detail->tracts+=v.tract_count;}
  if(v.kit_pad<16){
   if(v.kit_insert.reserves_talk(unsigned(v.kit_insert_target[0])))++talk;
   else if(detail && !v.sound_locked && v.kit_hit_locks[0]==255 && v.sampler_source_epoch==sampler_source_epoch_[p.owner])++detail->pad_extra[p.owner][v.kit_pad];
  }
  if(v.composite)talk+=layer_talk_slots(v.leaf->fx);
 }
 return talk;
}
void Engine::publish_talk_guard(const ChimeraMix& mix){
 const bool active=mix.owner<kTracks && mix.tracts;
 if(!active && !talk_guard_active_)return;
 talk_guard_active_=active;
 const bool one_more=active && mix.tracts>chimera_capacity(mix.talk+1);
 for(unsigned t=0;t<kTracks;++t){
  uint32_t word=0;
  if(active){
   word=mix.owner+1u+(mix.layer?32u:0u);
   if(one_more){
    word|=((~mix.track_slots>>(2*t))&3u)<<6;
    if(t<8)word|=((~uint32_t(mix.group_slots)>>(2*t))&3u)<<8;
   }
   for(unsigned pad=0;pad<16;++pad)if(mix.pad_extra[t][pad] &&
      mix.tracts>chimera_capacity(mix.talk+mix.pad_extra[t][pad]))word|=1u<<(10+pad);
  }
  __atomic_store_n(&talk_guard_[t],word,__ATOMIC_RELEASE);
 }
}
void Engine::reconcile_chimera_load(){
 chimera_load_dirty_=false;
 // TALK can be enabled by a lock or a pad after note-on. Preserve its
 // processing and retire the whole affected Layer before mixing this sample.
 ChimeraMix mix{};
 if(!active_tracts()){publish_talk_guard(mix);return;}
 const unsigned talk=chimera_talk_slots(0,&mix);mix.talk=uint8_t(talk);
 if(chimera_capacity(talk)){publish_talk_guard(mix);return;}
 publish_talk_guard(ChimeraMix{});
 for(auto& p:poly_voices_){
  if(p.owner>=kTracks || p.voice.instrument!=unsigned(Instrument::Chimera))continue;
  chimera_last_stopped_=p.owner;chimera_last_stop_talk_=uint8_t(talk);
  auto* head=&p.voice;
  if(head->composite){
   for(;;){
    auto* before=head;
    for(auto& peer:poly_voices_)if(peer.owner==p.owner && peer.voice.composite && peer.voice.layer_peer==head)head=&peer.voice;
    if(before==head)break;
   }
  }
  while(head){
   auto* next=head->layer_peer;
   for(auto& peer:poly_voices_)if(&peer.voice==head){release_poly(peer,true);break;}
   head=next;
  }
  __atomic_add_fetch(&probe_budget_releases_,1,__ATOMIC_RELAXED);
 }
}
uint8_t Engine::plan_shared(unsigned t,Instrument engine,unsigned model,bool poly,const Voice* protect,SharedVoicePlan& victims,unsigned units,unsigned tract_limit)const{
 const auto* descriptor=engine_descriptor(unsigned(engine));if(!descriptor)return 255;
 const auto& policy=descriptor->polyphony;const auto resource=policy.resource;
 if(resource==VoiceResource::None || !policy.shared_slots || policy.shared_slots>kSharedVoiceCapacity)return 255;
 // HardwareProfile: cost unit prices stay common; the live polyphony
 // budgets (voice limit, shared cost budget, shared slots) scale with the
 // board profile (src/hardware_profile.h; factor measured on device,
 // PI5_PERF_PROFILE.md S9-S10). Layer admission scales too -- see
 // layer_admission() below.
 const unsigned budget=hardware::scaled(policy.shared_budget);
 const unsigned slot_count=hardware::scaled_slots(policy.shared_slots,resource==VoiceResource::Chimera?chimera_slots_:kSharedVoiceCapacity);
 unsigned limit=hardware::scaled(instrument_voice_limit(engine,model)),incoming=units*engine_voice_cost(engine,model);
 unsigned main=poly && engine_voice_resource(voices_[t].instrument)==resource && voices_[t].env>=0.00001f?1:0;
 if(!limit || limit<=main || incoming>budget)return 255;
 unsigned allowed=limit-1-main;
 uint32_t planned=0;
 SharedVoicePlan plan{};
 unsigned count=0,cost=0,occupied=0;
 for(uint32_t mask=poly_active_;mask;mask&=mask-1){
  const auto& p=poly_voices_[__builtin_ctz(mask)];
  if(engine_voice_resource(p.voice.instrument)!=resource)continue;
  count+=p.owner==t;
  occupied+=p.voice.tract_count;
  cost+=p.voice.tract_count*engine_voice_cost(Instrument(p.voice.instrument),p.voice.model);
 }
 auto plan_release=[&](unsigned owner){
  unsigned old=oldest_shared(resource,owner,protect,planned);
  if(old==kPolyVoiceCapacity || ((twin_capture_triggering_ || audition_triggering_) && poly_voices_[old].owner!=t))return false;
  const auto& voice=poly_voices_[old].voice;
  cost-=voice.tract_count*engine_voice_cost(Instrument(voice.instrument),voice.model);
  occupied-=voice.tract_count;
  planned|=uint32_t(1)<<old;
  plan.indices[plan.count++]=uint8_t(old);
  return true;
 };
 while(!layer_launching_ && count>allowed){if(!plan_release(t))return 255;--count;}
 if(!poly){victims=plan;return 255;}
 while(cost+incoming>budget || (resource==VoiceResource::Chimera && (occupied+units>slot_count || occupied+units>tract_limit))){if(layer_launching_ || !plan_release(kTracks))return 255;}
 bool used[kSharedVoiceCapacity]{};
 for(uint32_t mask=poly_active_&~planned;mask;mask&=mask-1){
  const auto& p=poly_voices_[__builtin_ctz(mask)];
  if(engine_voice_resource(p.voice.instrument)==resource && p.voice.shared_slot<slot_count){
   used[p.voice.shared_slot]=true;
   for(unsigned n=1;n<p.voice.tract_count;++n)used[p.voice.tract_slots[n]]=true;
  }
 }
 unsigned found=0;
 for(unsigned i=0;i<slot_count;++i)if(!used[i]){
  plan.slots[found++]=uint8_t(i);
  if(found==units){victims=plan;return plan.slots[0];}
 }
 return 255;
}
// Continue the last audible sample briefly when the pool must be reused
// immediately. A normal Note Off still uses the instrument's release.
void Engine::fade_stolen_voice(const PolyVoice& slot){
 if(slot.owner>=kTracks || slot.voice.midi_note)return;
 auto& tail=declick_[slot.owner];
 tail.l+=slot.voice.last_l;
 tail.r+=slot.voice.last_r;
 tail.remaining=64;
}
void Engine::release_shared(const SharedVoicePlan& victims){
 for(unsigned i=0;i<victims.count;++i){
  auto& victim=poly_voices_[victims.indices[i]];
  fade_stolen_voice(victim);
  release_poly(victim,true);
  __atomic_add_fetch(&probe_budget_releases_,1,__ATOMIC_RELAXED);
 }
}
void Engine::set_poly_owner(PolyVoice& slot,unsigned owner){
 va_candidates_dirty_=true;
 const uint32_t bit=uint32_t(1) << (&slot-poly_voices_);
 if(slot.owner<16){
  auto& siblings=poly_track_mask_[slot.owner];
  siblings&=~bit;
  // A short leaf may end while the rest of its Layer is still sounding.
  // Splice it out before another note can reuse this slot.
  if(slot.voice.composite){
   for(uint32_t mask=siblings;mask;mask&=mask-1){
    auto& v=poly_voices_[__builtin_ctz(mask)].voice;
    if(v.layer_peer==&slot.voice)v.layer_peer=slot.voice.layer_peer;
   }
   slot.voice.layer_peer=nullptr;
  }
 }
 slot.owner=uint8_t(owner);
 if(owner<16){
  poly_track_mask_[owner]|=bit;
  poly_active_|=bit;
 }else{
  poly_active_&=~bit;
  // A retired voice no longer participates in the render sweep.
  if(bundle_tracking_ready_)bundle_forget(16+unsigned(&slot-poly_voices_));
 }
}

uint32_t Engine::oldest_layer_tail(unsigned t,bool same_track,uint32_t planned)const{
 uint32_t heads=0,linked=0;
 for(unsigned i=0;i<kPolyVoiceCapacity;++i){
  const auto& p=poly_voices_[i];
  if(p.owner>=16 || !p.voice.composite || (same_track && p.owner!=t))continue;
  heads|=uint32_t(1)<<i;
  if(!p.voice.layer_peer)continue;
  for(uint32_t mask=poly_track_mask_[p.owner];mask;mask&=mask-1)
   if(&poly_voices_[__builtin_ctz(mask)].voice==p.voice.layer_peer){linked|=mask&-mask;break;}
 }
 uint32_t oldest=0;
 uint64_t age=0;
 for(heads&=~(linked|planned);heads;heads&=heads-1){
  const auto& head=poly_voices_[__builtin_ctz(heads)];
  if(oldest && head.age>=age)continue;
  uint32_t group=0;
  const PolyVoice* part=&head;
  while(part){
   if(!part->voice.released || part->pending){group=0;break;}
   group|=uint32_t(1)<<(part-poly_voices_);
   const auto* next=part->voice.layer_peer;
   if(!next)break;
   part=nullptr;
   for(uint32_t mask=poly_track_mask_[head.owner];mask;mask&=mask-1){
    const auto& slot=poly_voices_[__builtin_ctz(mask)];
    if(&slot.voice==next){part=&slot;break;}
   }
  }
  if(group){oldest=group;age=head.age;}
 }
 return oldest;
}

void Engine::steal_layer_tails(uint32_t victims,unsigned groups){
 for(;victims;victims&=victims-1){
  auto& p=poly_voices_[__builtin_ctz(victims)];
  fade_stolen_voice(p);
  release_poly(p,true);
 }
 poly_steals_.triggered+=groups;poly_steals_.released+=groups;
 __atomic_add_fetch(&probe_steals_triggered_,groups,__ATOMIC_RELAXED);
 __atomic_add_fetch(&probe_steals_released_,groups,__ATOMIC_RELAXED);
}
// Executed on note admission or a route change. Main sequencer voices, poly
// voices and Layer leaves all share the same audio-owner view of reservations.
Engine::LayerGate Engine::wavetable_gate(unsigned t,WavetableLoad incoming,unsigned extra_cost,
                                         const Voice* replace,uint32_t victims,bool layer)const{
 WavetableLoad local=incoming;
 unsigned total=incoming.cost()+extra_cost,layer_track=layer?total:0;
 auto count=[&](const Voice& v,unsigned owner){
  if(&v==replace || (!v.composite && v.env<.00001f))return;
  const bool wt=v.instrument==unsigned(Instrument::Wavetable);
  if(wt && owner==t)local.add(v.wt_reserved);
  if(v.composite){total+=v.layer_cost;if(owner==t)layer_track+=v.layer_cost;}
  else if(wt)total+=v.wt_reserved.cost();
 };
 for(unsigned owner=0;owner<kTracks;++owner)count(voices_[owner],owner);
 for(uint32_t mask=poly_active_&~victims;mask;mask&=mask-1){
  const auto& p=poly_voices_[__builtin_ctz(mask)];
  count(p.voice,p.owner);
 }
 const auto& policy=engine_descriptor(unsigned(Instrument::Wavetable))->polyphony;
 if(local.oscillators>hardware::scaled(policy.voices/policy.base_cost) ||
    local.extended>hardware::scaled(policy.extended_limit))return LayerGate::TrackCost;
 if(layer && layer_track>hardware::scaled(VoiceBudget::layer_track))return LayerGate::TrackCost;
 return total>hardware::scaled(VoiceBudget::layer_total)?LayerGate::TotalCost:LayerGate::None;
}
LayerReason Engine::layer_admission(unsigned t,const LayerState& layer,unsigned key,unsigned velocity,uint8_t& selected,LayerGate& gate,uint32_t victims){
 gate=LayerGate::None;
 auto reason=layer_status(layer);if(reason!=LayerReason::Ready)return reason;unsigned incoming=layer_note_cost(layer,key,velocity,&selected);if(!selected)return LayerReason::Ready;if(!leaf_runtime_)return LayerReason::Voices;
 WavetableLoad wt{};
 for(unsigned i=0;i<layer.count;++i)if(selected&(1u<<i)){
  const auto& sound=layer.parts[i].sound;
  if(sound.instrument!=Instrument::Wavetable)continue;
  float values[kWavetableParameterCount];resolve_voice_bank(t,Instrument::Wavetable,sound.wavetable.values,values,&kDormantSoundRoutes);
  const auto load=wavetable_load(values);
  incoming=incoming-wavetable_load(sound.wavetable.values).cost()+load.cost();wt.add(load);
 }
 if(incoming>VoiceBudget::layer_note)return LayerReason::Cost;
 gate=wavetable_gate(t,wt,incoming-wt.cost(),nullptr,victims,true);
 if(gate!=LayerGate::None)return LayerReason::Cost;
 const uint32_t remaining=poly_active_&~victims;
 const unsigned free=kPolyVoiceCapacity-unsigned(__builtin_popcount(remaining));
 constexpr unsigned resources=unsigned(VoiceResource::Count);unsigned shared[resources]{},shared_cost[resources]{},need_shared[resources]{},need_shared_cost[resources]{};
 for(uint32_t mask=remaining;mask;mask&=mask-1){
  const auto& p=poly_voices_[__builtin_ctz(mask)];
  auto resource=engine_voice_resource(p.voice.instrument);if(resource!=VoiceResource::None){shared[unsigned(resource)]+=p.voice.tract_count;shared_cost[unsigned(resource)]+=p.voice.tract_count*engine_voice_cost(Instrument(p.voice.instrument),p.voice.model);}}
 for(unsigned i=0;i<layer.count;++i){if(!(selected&(1u<<i)))continue;const auto& child=layer.parts[i].sound;if(!engine_rate_supported(child.instrument,rate_))return LayerReason::Unsupported;
  if(child.instrument==Instrument::Wavetable && child.wavetable.values[WavetableTable]!=0 && !wavetable_bank(unsigned(child.wavetable.values[WavetableTable])))return LayerReason::Assets;
  if(engine_asset_mode(child.instrument)==EngineAssetMode::Sample && !samples_[child.sample_slot].frames)return LayerReason::Assets;
  if(child.instrument==Instrument::SoundFont && (!soundfont_resident(samples_[child.sample_slot].soundfont) || !soundfont_name(samples_[child.sample_slot].soundfont,unsigned(child.soundfont.values[0]),unsigned(child.soundfont.values[1]))))return LayerReason::Assets;
  auto resource=engine_voice_resource(unsigned(child.instrument));if(resource!=VoiceResource::None){unsigned r=unsigned(resource);unsigned units=child.instrument==Instrument::Chimera?chimera_unison(child.chimera):1;need_shared[r]+=units;need_shared_cost[r]+=units*engine_voice_cost(child.instrument,child.instrument==Instrument::Chimera?chimera_model(child.chimera):child.model);}}
 const unsigned ch=unsigned(VoiceResource::Chimera);
 if(need_shared[ch]){
  unsigned talk=0;
  unsigned models=0;layer_chimera_tracts(layer,selected,talk,&models);
  if(!chimera_models_supported(models) || shared[ch]+need_shared[ch]>chimera_tract_limit(talk,victims)){gate=LayerGate::Shared;return LayerReason::Voices;}
 }
 // Perf port (item 1, decision A 2026-11-15): layer admission uses the
 // scaled budgets. This deliberately gives up the option-(a) portability
 // guarantee -- a layer accepted on Pi 5 may be refused on Pi 4 -- and
 // the asymmetry is documented as a known constraint (hardware_profile.h),
 // the same class as the shared-budget scaling above. Measured basis:
 // with saturating fixtures the scaled gates convert silent refusals
 // into budget trims while the deadline record stays at baseline
 // (PI5_MAX_PERF_INVESTIGATION.md, 2026-11-15 verdicts).
 for(unsigned resource=1;resource<resources;++resource)if(need_shared[resource]){bool ready=resource==unsigned(VoiceResource::Plaits)?plaits_ && poly_plaits_:resource==unsigned(VoiceResource::Granular)?granular_!=nullptr:chimera_slots_!=0;const auto& policy=engine_descriptor(unsigned(resource==unsigned(VoiceResource::Plaits)?Instrument::PlaitsMacro:resource==unsigned(VoiceResource::Granular)?Instrument::Granular:Instrument::Chimera))->polyphony;if(!ready || shared[resource]+need_shared[resource]>hardware::scaled_slots(policy.shared_slots,resource==unsigned(VoiceResource::Chimera)?chimera_slots_:kSharedVoiceCapacity) || shared_cost[resource]+need_shared_cost[resource]>hardware::scaled(policy.shared_budget)){gate=LayerGate::Shared;return LayerReason::Voices;}}
 if(free<unsigned(__builtin_popcount(unsigned(selected)))){gate=LayerGate::Slots;return LayerReason::Voices;}
 return LayerReason::Ready;
}
}
