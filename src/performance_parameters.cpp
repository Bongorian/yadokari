// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "performance.h"
#include "layer_controls.h"
namespace groove {
auto Performance::audio_knob_value(unsigned i)const -> float{const auto& a=audio_lane();const auto& c=a.clips[audio_clip_cursor_];unsigned rate=c.asset<64?project_.assets[c.asset].metadata.rate:0;
  if(!i)return selected_+1;
  if(a.kind==TrackKind::Audio){switch(i){case 1:return audio_clip_cursor_+1;case 2:return 1+float(c.tick)/3840;case 3:return rate?float(c.first)/rate:0;case 4:return rate?float(c.first+c.frames)/rate:0;case 5:return c.gain;case 6:return a.pan;case 7:return a.source;default:return 0;}}
  switch(i){case 1:return a.source;case 2:return unsigned(a.length);case 3:return a.bars;case 4:return a.feedback;case 5:return a.gain;case 6:return a.pan;default:return 0;}
 }
auto Performance::audio_knob(unsigned i,int delta) -> bool{if(!i)return select_track(unsigned(bounded(int(selected_)+delta,0,15)));if(live_recording_ || recording_file_busy_ || file_action_pending())return false;auto a=audio_lane();auto& c=a.clips[audio_clip_cursor_];
  if(a.kind==TrackKind::Audio){unsigned rate=c.asset<64?project_.assets[c.asset].metadata.rate:0;unsigned total=c.asset<64?project_.assets[c.asset].metadata.frames:0;
   switch(i){case 1:audio_clip_cursor_=uint8_t(bounded(int(audio_clip_cursor_)+delta,0,kAudioClips-1));dirty_=true;return true;case 2:c.tick=uint32_t(bounded(int(c.tick/3840)+delta,0,1023))*3840;break;
   case 3:if(!rate || !c.frames)return false;{uint32_t end=c.first+c.frames;c.first=uint32_t(bounded(int(c.first)+delta*int(rate/100),0,int(end-1)));c.frames=end-c.first;}break;
   case 4:if(!rate || !c.frames)return false;c.frames=uint32_t(bounded(int(c.frames)+delta*int(rate/100),1,int(total-c.first)));break;
   case 5:c.gain=fmaxf(0,fminf(2,c.gain+delta*0.02f));break;case 6:a.pan=fmaxf(-1,fminf(1,a.pan+delta*0.02f));break;case 7:a.source=uint8_t(bounded(int(a.source)+delta,0,kCaptureMax));break;default:return false;}
  }else{switch(i){case 1:a.source=uint8_t(bounded(int(a.source)+delta,0,kCaptureMax));break;case 2:a.length=LoopLength(bounded(int(a.length)+delta,0,2));break;case 3:a.bars=uint8_t(bounded(int(a.bars)+delta,1,kLoopMaxBars));break;case 4:a.feedback=ui::clamp01(a.feedback+delta*0.02f);break;case 5:a.gain=fmaxf(0,fminf(2,a.gain+delta*0.02f));break;case 6:a.pan=fmaxf(-1,fminf(1,a.pan+delta*0.02f));break;default:return false;}}
  return set_audio_lane(selected_,a);
 }
auto Performance::knob_overlay_mask()const -> uint8_t{uint8_t mask=0;if(help_visible() || (modal_active() && !browser_editing()))return 0;for(unsigned i=0;i<8;++i)if((knob_touched(i) || now_ms_<knob_overlay_until_[i]) && knob_label(i)[0])mask|=uint8_t(1u<<i);return mask;}
auto Performance::set_control_all(bool on) -> bool{if(release_control_all_)return false;Command c{CommandType::SetControlAll,0,0,uint16_t(on)};c.scalar=0;c.parameter=3;if(!send(c))return false;control_all_=on;control_all_parameter_=3;control_all_position_=0.5f;if(on){set_mode(UiMode::Perform);set_performance_page(PerformMorph);}dirty_=true;return true;}
auto Performance::select_control_all_target(int delta,bool category) -> bool{
  if(!control_all_ || mode_!=UiMode::Perform || !delta)return false;
  const auto engine=track_const(selected_).instrument;ParameterTarget target=control_all_parameter_;
  if(category){const uint16_t starts[]={1,64,128,67,10,70,87,256,260,94,320,384,448,464,472,474,632};unsigned current=target_index(engine,target),next=target_count(engine);bool found=false;
   for(auto id:starts){if(id==128 && engine!=Instrument::ExternalMidi)continue;unsigned at=target_index(engine,id);if((delta>0 && at>current && (!found || at<next)) || (delta<0 && at<current && (!found || at>next))){next=at;found=true;}}
   if(target_count(engine)>kCommonMorphParameters && ((delta>0 && current<kCommonMorphParameters && (!found || kCommonMorphParameters<next)) || (delta<0 && current>kCommonMorphParameters && (!found || kCommonMorphParameters>next)))){next=kCommonMorphParameters;found=true;}
   if(found)target=target_at(engine,next);
  }else target=next_target(engine,target,delta);
  if(target==control_all_parameter_)return true;
  Command c{CommandType::SetControlAll,0,0,1};c.parameter=target;c.scalar=0;
  if(!send(c))return false;
  control_all_parameter_=c.parameter;control_all_position_=0.5f;dirty_=true;return true;
 }
auto Performance::reset_control_all_offset() -> bool{
  if(!control_all_ || mode_!=UiMode::Perform)return false;
  Command c{CommandType::SetControlAll,0,0,1};c.parameter=control_all_parameter_;c.scalar=0;
  if(!send(c))return false;
  control_all_position_=0.5f;dirty_=true;return true;
 }
auto Performance::core_parameter(unsigned i)const -> uint16_t{
 if(mode_==UiMode::Synth && !source_select_ && !wave_profile() && instrument_view_>=kFirstSynthDetailView){
  const auto inst=track_const(selected_).instrument;
  const auto* bank=synth_detail_bank(inst,instrument_view_);
  return bank && i<8 && bank->locals[i]?engine_target(inst,bank->locals[i]):0;
 }
 if(native_synth_page()){if(i>=8)return 0;if(track_const(selected_).instrument==Instrument::Texture){static const uint16_t blend[]={engine_target(Instrument::Texture,6),engine_target(Instrument::Texture,7),engine_target(Instrument::Texture,8),engine_target(Instrument::Texture,9),1,2,0,0},input[]={632,engine_target(Instrument::Texture,11),engine_target(Instrument::Texture,10),engine_target(Instrument::Texture,12),engine_target(Instrument::Texture,13),0,0,0};return instrument_view_==2?blend[i]:instrument_view_==3?input[i]:engine_ui_reference(Instrument::Texture,engine_core_reference(Instrument::Texture,i));}if(instrument_view_==2){static const uint16_t exciter[]={engine_target(Instrument::Resonator,1),engine_target(Instrument::Resonator,6),engine_target(Instrument::Resonator,7),0,0,0,0,0};return exciter[i];}return engine_ui_reference(Instrument::Resonator,engine_core_reference(Instrument::Resonator,i));}if(mode_!=UiMode::Synth || source_select_ || wave_profile() || instrument_view_!=0 || i>=8)return 0;const auto* page=engine_page_descriptor(unsigned(track_const(selected_).instrument));if(!page)return 0;uint16_t id=engine_ui_reference(track_const(selected_).instrument,engine_core_reference(track_const(selected_).instrument,i));return id;}
auto Performance::synth_parameter(unsigned index)const -> uint16_t{if(native_synth_page())return 0;if(index==0 && shifted() && instrument_view_==0)return 0;if(index>=8 || mode_!=UiMode::Synth || wave_profile())return 0;if(instrument_view_==1)return channel_parameter(index);
 if(track_const(selected_).instrument==Instrument::Chimera && !source_select_){
  if(instrument_view_==4 && (index>=6 || (shifted() && index>=4)))return engine_target(Instrument::Chimera,ChimeraUnison+(index+2)%4);
  const unsigned first=instrument_view_==3?ChimeraBody:instrument_view_==2?ChimeraTipX:instrument_view_==4?ChimeraVelum:kChimeraParameterCount;
  const unsigned end=instrument_view_==3?ChimeraTipX:instrument_view_==2?ChimeraVelum:ChimeraProgram;
  if(instrument_view_==3 && index>=6)return engine_target(Instrument::Chimera,index==6?ChimeraProgram:shifted()?ChimeraVoiceMode:ChimeraSpecies);
  if(first+index<end && engine_parameter(Instrument::Chimera,first+index)->ui.tier==EngineEditTier::Detail)return engine_target(Instrument::Chimera,first+index);
  return 0;
 }
 if(instrument_view_==2){Instrument inst=track_const(selected_).instrument;if((inst==Instrument::Additive || inst==Instrument::PhaseDist || inst==Instrument::Formant || inst==Instrument::Granular) && index>=2 && index<=5)return engine_target(inst,index+3);if(inst==Instrument::VirtualAnalog && index>=2 && index<=5)return engine_target(inst,11+index-2);if(inst==Instrument::DaisySynth && index>=2 && index<=5)return engine_target(inst,index-2);if(inst==Instrument::WestCoast){if(index==0)return engine_target(inst,0);if(index==1)return engine_target(inst,3);}if(index==6)return 1;if(inst==Instrument::Acid || inst==Instrument::PlaitsMacro){if(index==0)return engine_target(inst,3);if(index==1)return engine_target(inst,inst==Instrument::Acid?2:4);}}return 0;}
auto Performance::layer_knob(unsigned i,int change) -> bool{
 if(i==0)return select_track(unsigned(bounded(int(selected_)+change,0,15)));
 const auto& layer=track_const(selected_).layer;
 if(i==1){layer_cursor_=uint8_t(bounded(int(layer_cursor_)+change,0,layer.count<4?layer.count:3));return true;}
 if(i==2){layer_pool_cursor_=uint16_t(bounded(int(layer_pool_cursor_)+change,0,kPresetSlots-1));return true;}
 if(i==7){layer_edit_page_=uint8_t(bounded(int(layer_edit_page_)+change,0,4));return true;}
 if(i<3 || i>6 || layer_cursor_>=layer.count)return false;
 Command after{CommandType::ApplySound,selected_,0,0},before=after;snapshot_sound(before.sound(),track_const(selected_));after.sound()=before.sound();
 if(!edit_layer_knob(layer_edit_page_,i,after.sound().layer.parts[layer_cursor_],change,shifted()))return false;
 return edit(after,before);
}
auto Performance::snap_parameter(uint16_t id,float value)const -> float{if(center_snap_){const auto* d=target_descriptor(id);if(d && d->minimum<0 && d->maximum>0 && fabsf(d->initial-(d->minimum+d->maximum)*.5f)<.000001f){float old=editing_parameter(id);if(old!=d->initial && (old-d->initial)*(value-d->initial)<=0)value=d->initial;}}return value;}
unsigned Performance::talk_edit_owner(uint16_t id,float value,bool enable)const{
 const auto state=track_const(selected_);
 unsigned index=selected_,bit=0;
 if((id==94 || id==98) && value>=kTalkFx && value<kFxCount){
  const unsigned slot=(id-94)/4;
  if((!enable && (state.insert_disabled&(1u<<slot))) || state.frozen_asset<kSampleAssets)return kTracks;
  bit=6+slot;
 }else if((id==102 || id==103) && value>.5f && is_talk(unsigned(state.insert_fx[4*(id-102)])) && state.frozen_asset>=kSampleAssets){
  bit=6+id-102;
 }else if(id>=384 && id<448 && group_fx_field(id)%4==0 && value>=kTalkFx && value<kFxCount){
  index=group_fx_group(id);bit=8+group_fx_field(id)/4;
 }else if(id>=320 && id<384 && (id-320)%4==0 && value>=kTalkFx && value<kFxCount){
  bit=10+(id-320)/4;
 }else return kTracks;
 const uint32_t guard=engine_.live_talk_guard(index);
 return guard&(1u<<bit)?(guard&31u)-1:kTracks;
}
bool Performance::confirm_talk(uint16_t id,float value,unsigned owner,unsigned vowel_slot){
 if(!confirm_erase(UiErase::TalkChange))return false;
 pending_talk_parameter_=id;pending_talk_value_=value;pending_talk_owner_=uint8_t(owner);
 pending_vowel_slot_=uint8_t(vowel_slot);
 copy_text(talk_prompt_,sizeof talk_prompt_,(engine_.live_talk_guard(0)&32u)?"TALK STOPS T00 LAYER. APPLY?":"TALK STOPS T00 CHIMERA. APPLY?");
 talk_prompt_[12]=char('0'+(owner+1)/10);talk_prompt_[13]=char('0'+(owner+1)%10);
 return true;
}
auto Performance::set_parameter(uint16_t id,float value) -> bool{
 const unsigned owner=talk_edit_owner(id,value);
 if(owner<kTracks){confirm_talk(id,value,owner);return false;}
 return apply_parameter(id,value);
}
auto Performance::apply_parameter(uint16_t id,float value) -> bool{
  if(unavailable_target(id))return false;
  value=snap_parameter(id,value);
  if(engine_target(id)){if(target_engine(id)!=track_const(selected_).instrument || !valid_target_value(id,value))return false;Command after{CommandType::SetEngineParameter,selected_,0,0},before=after;after.parameter=before.parameter=uint16_t(target_local(id));after.scalar=value;before.scalar=engine_parameter_value(track_const(selected_),target_local(id));if(project_.morph_enabled && !sound_attribute_target(id)){after.step=before.step=1;after.scalar2=after.scalar3=value;const auto& a=project_.morph_a[selected_];const auto& b=project_.morph_b[selected_];before.scalar2=a.engine==target_engine(id)?a.engine_values[target_local(id)]:before.scalar;before.scalar3=b.engine==target_engine(id)?b.engine_values[target_local(id)]:before.scalar;}return edit(after,before);}if(!valid_parameter(id,value)) return false;
  Command after{CommandType::SetParameter,selected_,2,0}; after.parameter=id; after.scalar=value; Command before=after; before.scalar=parameter_base(project_,track(selected_),id);unsigned mt=((id>=64 && id<=76) || (id>=384 && id<474))?0:selected_;if((morph_index(id)<kCommonMorphParameters || engine_local_parameter(track_const(selected_).instrument,id)>=0) && project_.morph_enabled && (((id>=64 && id<=76) || (id>=384 && id<474)) || project_.active_pattern==project_.clips[selected_].pattern)){after.step=before.step=1;after.scalar2=after.scalar3=value;before.scalar2=morph_endpoint(project_.morph_a[mt],track_const(selected_),id);before.scalar3=morph_endpoint(project_.morph_b[mt],track_const(selected_),id);} if(id>=128 && id<256){after.value=1;before.value=(track_const(selected_).midi_cc_used[(id-128)/8]&(1u<<((id-128)%8)))?1:2;}if(id>=260 && id<=261){after.value=1;before.value=(track_const(selected_).expression_used&(1u<<(id-260)))?1:2;}int local=engine_local_parameter(track_const(selected_).instrument,id);if(local>=0){after.type=before.type=CommandType::SetEngineParameter;after.parameter=before.parameter=uint16_t(local);}return edit(after,before);
 }
auto Performance::morph(float position)  -> bool{
  if(!(position>=0 && position<=1)) return false;
  if(mode_==UiMode::Perform && performance_page_==3)return mutation_set(track_const(selected_).mutation.seed,unsigned(position*100+0.5f),false);
  if(control_all_){Command c{CommandType::SetControlAll,0,0,1};c.scalar=(position-0.5f)*2;c.parameter=control_all_parameter_;if(!send(c))return false;control_all_position_=position;dirty_=true;return true;}
  // A factory/empty project can have identical A and B snapshots. Make the
  // first strip gesture audible while keeping all changes inside safe ranges.
  bool seed=morph_snapshots_equal(project_);
  if(seed){
   if(!engine_.morph_stage_ready(0) || !engine_.morph_stage_ready(1) || engine_.command_space()<4)return false;
   if(!store_morph(0))return false;
   for(unsigned t=0;t<kTracks;++t){
    auto& a=project_.morph_a[t];auto& b=project_.morph_b[t];b=a;
    b.values[morph_index(1)]=a.values[morph_index(1)]*0.85f;
    b.values[morph_index(3)]=a.values[morph_index(3)]>0.25f?0.25f:a.values[morph_index(3)];
    b.values[morph_index(4)]=a.values[morph_index(4)]<0.12f?0.12f:a.values[morph_index(4)];
    b.values[morph_index(5)]=a.values[morph_index(5)]<0.18f?0.18f:a.values[morph_index(5)];
    b.values[morph_index(10)]=a.values[morph_index(10)]<0.12f?0.12f:a.values[morph_index(10)];
    b.values[morph_index(64)]=a.values[morph_index(64)]<0.15f?0.15f:a.values[morph_index(64)];
   }
   if(!engine_.stage_morph(1,project_.morph_b))return false;
  }
  if(!project_.morph_enabled) {
   if(!send({CommandType::SetMorphEnabled,0,0,1})) return false;
   project_.morph_enabled=true;
  }
  Command c{CommandType::SetMorph,0,0,0}; c.scalar=position; if(!send(c)) return false; project_.morph_position=position; dirty_=true; return true;
 }
auto Performance::store_morph(unsigned side)  -> bool{
  if(side>1 || !engine_.morph_stage_ready(side) || !engine_.command_space())return false;
  for(unsigned t=0;t<16;++t)capture_parameter_snapshot(side?project_.morph_b[t]:project_.morph_a[t],project_,t);
  if(!engine_.stage_morph(side,side?project_.morph_b:project_.morph_a))return false;
  dirty_=true; return true;
 }
auto Performance::source_knob(unsigned index,int change) -> bool{
  if(index==0){int family=bounded(source_family_index_of(source_cursor_)+change,0,8);return select_source(source_family_first(family));}
  if(index==1){return select_source(unsigned(step_engine_display(Instrument(source_cursor_),change)));}
  if(index==2)return browser_.count?move_preset_library(change):false;
  if(index==4){const auto& t=track_const(selected_);Command after{CommandType::SetNote,selected_,0,uint16_t(bounded(int(t.root_note)+change,0,127))},before=after;before.value=t.root_note;return edit(after,before);}
  if(index==5 || index==6){uint16_t id=uint16_t(index-4);return set_parameter(id,clamp_parameter(id,editing_parameter(id)+change*(index==5?0.02f:0.04f)));}
  if(index==7)return false;
  return false;
 }
auto Performance::parameter_name(uint16_t id)const -> const char*{
 if((id>=32 && id<=36) || (engine_target(id) && target_engine(id)==Instrument::Chimera && target_local(id)<kChimeraMacroCount)){
  const auto state=track_const(selected_);
  if(state.instrument==Instrument::Chimera && chimera_model(state.chimera)>=3){
   static const char* names[4][kChimeraMacroCount]={
    {"DRIVE","TENSION","BEAK","SYRINX MIX","PRESSURE"},
    {"PULSE DEPTH","BRIGHTNESS","MOUTH","PULSE RATE","PRESSURE"},
    {"CHAOS","HISS","MOUTH","NOSTRILS","PRESSURE"},
    {"TRUMPET","CHAOS","TRUNK FINE","TRUNK MIX","PRESSURE"}
   };
   return names[chimera_model(state.chimera)-3][engine_target(id)?target_local(id):unsigned(id-32)];
  }
 }
 if(id>=256 && id<260){static const char* rpn[]={"RPN 1","RPN 2","RPN 3","RPN 4"};static const char* nrpn[]={"NRPN 1","NRPN 2","NRPN 3","NRPN 4"};return track_const(selected_).nrpn[id-256].registered?rpn[id-256]:nrpn[id-256];}if(id>=32 && id<=36 && unsigned(id-32)<instrument_descriptor(unsigned(track_const(selected_).instrument))->macro_controls)return instrument_control_name(track_const(selected_).instrument,id-32);const auto* d=target_descriptor(id);return d?d->name:"";}
auto Performance::fx_knob_control(unsigned index)const -> FxChoice{unsigned type=0,field=0;if(mode_==UiMode::Effects && fx_page_==3){field=index%4;type=unsigned(knob_value(index/4*4));}else if((mode_==UiMode::Effects && fx_page_==4) || (mode_==UiMode::Routing && routing_fx_page_)){if(index==2 || index==3){field=index-1;type=unsigned(knob_value(1));}}const auto* fx=fx_descriptor(type);return fx && field>=1 && field<=2?fx->controls[field-1]:FxChoice{"",nullptr,0};}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::knob_label(unsigned index) const  -> const char*{
  if(modal_active() && !browser_editing() && !composition_modal_ && !twin_modal_ && stretch_modal()!=1)return "";
  if(scene_panel() && !modal_active())return index==0?"SCENE":index==1?"BARS":"";
  if(mode_==UiMode::Browser && browser_.new_project_list && !browser_editing())return index==0?"NEW PROJECT":"";
  if(composition_modal_==3)return block_knob(index).label;
  if(composition_modal_)return (composition_modal_==2?scene_destination_knob(index):variation_knob(index,variation_)).label;
  if(mode_==UiMode::Generate && gen_page_==5)return harmony_knob(index).label;
  if(mode_==UiMode::Clip && !clip_follow_page_ && shifted() && index==7)return copy_scope_knob().label;
  if(twin_modal_){static const char* labels[]={"LOW NOTE","HIGH NOTE","INTERVAL","VELOCITY","HOLD MS","LIMIT MS","",""};return twin_modal_==1 && index<8?labels[index]:"";}
  if(step_attribute_knob(index))return index==2?"ACCENT":"SLIDE";
  if(browser_editing())return index==3 && preset_fx_editing()?"DUPLICATE":index==2 && preset_fx_editing()?"INCLUDE FX":browser_confirmation()?"":index==0?"CURSOR":index==1?"CHARACTER":"";
  if(transfer_view_.active)return "";
  if(library_catalog_controls())return index==0?(browser_.library_kits?"KIT":"PRESET"):index==1?"TRACK":index==2?(browser_.library_kits?"":"ENGINE"):index==3?"ORIGIN":"";
  if(input_values()){static const char* names[]={"TEMPO","ROOT","SCALE","OCTAVE","VELOCITY","GATE","SHAPE","INVERSION"};
  if(index==4 && step_chord_editor())return "STEP VEL";
  if(index==5)return step_chord_editor()?"STEP GATE":"";
  return index<8 && (index<6 || mode_==UiMode::Chord)?names[index]:"";}
  if(index>=8)return "";
  if(synth_core_page()){
   const auto target=core_parameter(index);
   if(target==3 && track_const(selected_).instrument==Instrument::Acid)return "TRACK CUTOFF";
   return target?parameter_name(target):"";
  }if(layer_page()){if(index<3){static const char* names[]={"TRACK","CHILD","POOL SLOT"};return names[index];}if(index==7)return "EDIT PAGE";const auto& layer=track_const(selected_).layer;return layer_knob_control(layer_edit_page_,index,layer_cursor_<layer.count?&layer.parts[layer_cursor_]:nullptr).label;}if(held_model_target(index))return "MODEL";if(audio_page())return audio_knob_name(index,audio_lane().kind);if(mode_==UiMode::Clip && clip_follow_page_)return index==4?"PRESET":clip_follow_knob_control(index).label;if(mode_==UiMode::Song){const auto control=song_knob_control(index,song_controls());return control.enabled?control.label:"";}
  if(repeat_mode_){if(index==0 && repeat_mode_==2)return "DIRECTION";if(index==1 && repeat_mode_==2)return "OCTAVES";return index==2?"GATE %":index==3?"LATCH":"";}
  if(index<8 && track_const(selected_).instrument==Instrument::DrumKit){
   static const char* pad[]={"TEMPO","SAMPLE","LEVEL","PAN","FILTER","DELAY SEND","REVERB SEND","CHOKE"};
   static const char* step[]={"TEMPO","SAMPLE LOCK","VELOCITY","PITCH","CHANCE","RATCHET","START LOCK","FILTER LOCK"};
   static const char* sampler[]={"PAD","SAMPLE","LEVEL","PAN","SPEED","REVERSE","CHOKE","PLAY MODE"};
   static const char* trim[]={"START","END","SPEED","FADE","CROSSFADE","ATTACK","RELEASE","PLAY MODE"};
   static const char* layers[]={"PAD","LAYER 2","VEL SPLIT","LAYER MODE","CHOKE","MUTE","REVERSE","LAYER 1"};    static const char* wave[]={"START","END","LOOP","SPEED","START FINE","END FINE","ATTACK","RELEASE"};    static const char* zones[]={"SLICE","SLICE START","SLICE END","CHOKE","ZONE","KEY LOW","KEY HIGH","ROOT"};
   if(kit_edit_page())return index==0?"PAD":shifted() && index==7?"LAYER MODE":pad[index];
   if(mode_==UiMode::Pad)return shifted() && index==7?"LAYER MODE":pad[index];
   if(mode_==UiMode::Step)return lock_path() && index==7?"REVERSE LOCK":lock_path() && index==3?"MICRO":lock_path() && index==2?"LEVEL LOCK":lock_path() && index==4?"DELAY LOCK":lock_path() && index==5?"REVERB LOCK":step[index];
   if(mode_==UiMode::Sampler && sampler_page_==4 && zone_vel_ && index>=5 && index<=6)return index==5?"VEL LOW":"VEL HIGH";
    if(mode_==UiMode::Sampler)return (sampler_page_==1?trim:sampler_page_==2?layers:sampler_page_==3?wave:sampler_page_==4?zones:sampler)[index];
  }

  if(native_synth_page())return parameter_name(core_parameter(index));
  if(core_parameter(index))return parameter_name(core_parameter(index));
  if(source_select_ && mode_==UiMode::Synth){if(index==2 && !browser_.count)return "";static const char* names[]={"FAMILY","ENGINE","SOUND","","ROOT","LEVEL","PAN",""};return index<8?names[index]:"";}
  if(mode_==UiMode::Browser){static const char* names[]={"SELECT","LOAD TRACK","LOADED ROOT","LOADED BPM","MAIN","CUE","AUDITION LEVEL","FAV FILTER"};static const char* midi_names[]={"SELECT","TRACK","MIDI CH","","MAIN","CUE","AUDITION LEVEL","FAV FILTER"};return index<8?(midi_browser()?midi_names[index]:names[index]):"";}
  if(mode_==UiMode::Routing && routing_fx_page_ && group_send_page_){static const char* names[]={"GROUP","DELAY SEND","REVERB SEND","GAIN","OUTPUT","ASSIGN","TRACK","PARALLEL"};return index<8?names[index]:"";}
  if(mode_==UiMode::Routing && routing_fx_page_){static const char* names[]={"GROUP","TYPE","A","B","MIX","GAIN","OUTPUT","ASSIGN"};if(index==1)return group_fx_slot_?"FX2 TYPE":"FX1 TYPE";if(index==2 || index==3)return track_insert_control_name(unsigned(knob_value(1)),index-1);return index<8?names[index]:"";}
  if(mode_==UiMode::Routing && !routing_fx_page_ && index==6)return "";
  if(mode_==UiMode::Routing){static const char* names[]={"MAIN","CUE","AUDITION LEVEL","MONITOR","TRACK BUS","INPUT BUS","CAPTURE BUS","TRACK"};static const char* group_names[]={"GROUP","GROUP GAIN","GROUP OUT","ASSIGN","TRACK BUS","INPUT BUS","CAPTURE BUS","TRACK"};return index<8?(shifted()?group_names[index]:names[index]):"";}
  if(mode_==UiMode::Diagnostics)return "";
  if(mode_==UiMode::Sampler && sampler_page_==1){static const char* names[]={"START","END","SPEED","FADE","CROSSFADE","ATTACK","RELEASE","PLAY MODE"};return names[index];}
  if(mode_==UiMode::Sampler && sampler_page_==2){static const char* names[]={"SLICE","SLICE START","SLICE END","SLICES","CHOKE","PAD","PAD SLICE","REVERSE"};return shifted() && index==0?"STEP SLICE":shifted() && index==7?"STEP REVERSE":names[index];}   if(mode_==UiMode::Sampler && sampler_page_==3){static const char* names[]={"START","END","LOOP","SPEED","START FINE","END FINE","ATTACK","RELEASE"};return names[index];}   if(mode_==UiMode::Sampler && sampler_page_==4){static const char* names[]={"SLICE","SLICE START","SLICE END","CHOKE","ZONE","KEY LOW","KEY HIGH","ROOT"};if(zone_vel_ && index==5)return "VEL LOW";if(zone_vel_ && index==6)return "VEL HIGH";return names[index];}
  if(index>=8){return "";}

  if(mode_==UiMode::Synth && instrument_view_==3 && (unsigned(track_const(selected_).instrument)>=unsigned(Instrument::WaveSequence) && unsigned(track_const(selected_).instrument)<=unsigned(Instrument::SpectralFreeze))){if(index==6 && shifted())return "TUNE NOTE";if(index==7 && shifted())return "CENTS";const auto* d=engine_page_descriptor(unsigned(track_const(selected_).instrument));const char* tail=d&&d->lab_tail==LabTail::SampleSlot?"SAMPLE SLOT":d&&d->lab_tail==LabTail::Fold?"FOLD":"";const char* names[]={"LANE","CELL","CELL VALUE","LOOP LENGTH","MUTATION","ENV SOURCE","ENV DEPTH",tail};return names[index];}
  bool shift=controls_[0]&0x40;const auto& t=track_const(selected_);
  if(mode_==UiMode::Synth && wave_clock() && index==1)return "REF MHz";
  if(mode_==UiMode::Synth && !wave_profile() && instrument_view_==0 && shift && index==0)return "POOL SLOT";
  if(vowel_page()){
   if(!vowel_ready())return "";
   if(!vowel_voice()){
    if(index==3)return "TALK MIX";
    if(index==4)return "BODY";
    if(index==5)return "SOURCE";
   }
   if(index<2 && vowel_voice())return parameter_name(vowel_target(index));
   return index==0?"VOWEL X":index==1?"VOWEL Y":index==2?"PRESSURE":"";
  }
  if(vocoder_page()){
   static const char* names[]={"MODULATOR","CARRIER","MIX"};
   return vocoder_ready() && index<3?names[index]:"";
  }
  if(recording_page())return index==0?"RECORD BUS":index==1?"MONITOR":index==2?"BARS":index==3?"TRACK":"";
  if(mode_==UiMode::Perform && performance_page_>=PerformTools && !audio_page())return "";
  if(mode_==UiMode::Perform && performance_page_==4 && index<7){static const char* names[]={"FX AMOUNT","A/B MORPH","REPEAT RATE","SONG FX TYPE","SONG FX AMT","STEP","TRACK"};if(shifted() && index==3)return "LOCK FX TYPE";if(shifted() && index==4)return "LOCK FX AMT";return names[index];}
  if(mode_==UiMode::Perform && performance_page_==3)return index==0?"MUTATION %":"";
  if(mode_==UiMode::Perform && performance_page_==1){static const char* names[]={"MACRO 1","MACRO 2","MACRO 3","MACRO 4","MACRO 5","MACRO 6","MACRO 7","MACRO 8"};return names[index];}
  if(mode_==UiMode::Scene && index==5)return "STORE SLOT";
  if(mode_==UiMode::Step){if(step_hold_edit() && index>=2 && index<=6)return target_descriptor(uint16_t(32+index-2))->name;static const char* names[]={"TEMPO","NOTE","VELOCITY","GATE","CHANCE","RATCHET","MICRO","LENGTH"};return shift && index==1?(t.instrument==Instrument::Sampler?"SAMPLE LOCK":"SOUND LOCK"):shift && index==6?"SWING %":names[index];}
  if(mode_==UiMode::Modulation && modulation_page_==4){static const char* names[]={"SLOT","ENABLED","NUMBER","VALUE","LOCK FINE","TYPE","",""};return index==3 && shifted()?"VALUE LOCK":names[index];}
  if(mode_==UiMode::Modulation && modulation_page_==3 && shifted()){if(index==0)return "INPUT CH";if(index==1)return "INPUT TRACK";if(index==3)return "PROGRAM";if(index==7)return "SONG POS";}
  if(mode_==UiMode::Modulation && modulation_page_==2 && shifted()){static const char* names[]={"MACRO","ROUTE","SOURCE","LOW","HIGH","CURVE","TRACK MASK","POLARITY"};return names[index];}
  if(mode_==UiMode::Modulation && modulation_page_){static const char* names[][8]={{"LANE","TARGET","CELL","VALUE","LENGTH","MODE","ENABLED",""},{"MACRO","ROUTE","TARGET","LOW","HIGH","MODE","ALL TRACKS","ENABLED"},{"CHANNEL","CC","CC VALUE","TRANSPOSE","VELOCITY","SCALE ROOT","SCALE","SLAVE CLOCK"}};return names[modulation_page_-1][index];}
  if(mode_==UiMode::Settings){static const char* names[]={"MOTION","THEME","PIXEL ORDER","STRIP PROFILE","16-BIT VIEW","SCREEN LEVEL %","LED LEVEL","VELOCITY","INPUT GAIN dB","TUNER INPUT","LOCAL CONTROL","MULTITIMBRAL","SPACE UNIT","NETWORK MIDI","NET LATENCY ms"};unsigned id=setting_knob_control(index);return id<15?names[id]:"";}
  if(mode_==UiMode::Project){static const char* names[]={"ASSET","TRACK","PATTERN","POOL SLOT","","","",""};return names[index];}
  if(mode_==UiMode::Modulation){uint16_t ids[8];for(unsigned n=0;n<8;++n)ids[n]=modulation_parameter_id(n,track_const(selected_).lfo_sync>=.5f);return target_descriptor(ids[index])->name;}
  if(mode_==UiMode::Synth && instrument_view_==1 && synth_parameter(index))return channel_name(index);
  if(synth_parameter(index)){
   if(instrument_view_==2 && index==1 && t.instrument==Instrument::Acid)return "ENV AMT";
   return parameter_name(synth_parameter(index));
  }
  if(mode_==UiMode::Synth && !wave_profile() && (instrument_view_==2 || instrument_view_==4))return "";
  int wc=wave_control(index);if(wc>=0){static const char* names[]={"MACRO 1","MACRO 2","MACRO 3","MACRO 4","SN MODE","SN BASE","SN DEPTH","SN RATE","SN SYNC","SN RETRIG"};return names[wc];}
  if(mode_==UiMode::Scene){static const char* names[]={"TEMPO","CHAIN BARS","CHAIN ON","FOLLOW MODE","FOLLOW %","SCENE","SCENE BARS","SCENE %"};if(shifted() && index==6)return "WEIGHT";if(shifted() && index==7)return "CONDITION";return index<8?names[index]:"";}
  if(mode_==UiMode::Sampler){static const char* names[]={"PITCH","SLICE","SLICES","LOOP","REVERSE","LEVEL","FILTER","DRIVE"};return names[index];}
  if(mode_==UiMode::Generate && gen_page_){
   if(gen_page_==4){static const char* names[]={"ARP MODE","DIVISION","OCTAVES","","","","",""};return names[index];}
   static const char* accum[]={"PITCH ADD","LOW LIMIT","HIGH LIMIT","WRAP/BN/CL","RESET CYC","SCALE DEG","VEL ADD","GATE ADD"};
   static const char* groove[]={"PRESET","AMOUNT %","CELL","TIMING","VEL OFFSET","","",""};
   static const char* lane[]={"LANES ON","LANE","LENGTH","DIRECTION","CELL","VALUE","DURATION","TRIG SPEED"};
   return gen_page_==1?accum[index]:gen_page_==2?groove[index]:lane[index];
  }
  if(mode_==UiMode::Generate){static const char* names[]={"PULSES","ROTATE","CHANCE","RATCHET","MICRO","DIRECTION","CONDITION","VELOCITY"};return shift && index==6?"EVERY":shift && index==7?"GATE":names[index];}
  if(mode_==UiMode::Effects && fx_page_==5){static const char* names[]={"NODE","","","","KEY PARAM","","",""};return index<8?names[index]:"";}if(mode_==UiMode::Effects && fx_page_==4){static const char* names[]={"PAD","TYPE","A","B","MIX","DELAY SEND","REVERB SEND","LEVEL"};if(index==2 || index==3)return track_insert_control_name(unsigned(knob_value(1)),index-1);return names[index];}
  if(mode_==UiMode::Effects && fx_page_==3){unsigned slot=index/4,field=index%4,type=unsigned(knob_value(slot*4));if(!field)return slot?"FX2 TYPE":"FX1 TYPE";if(field==3)return slot?"FX2 MIX":"FX1 MIX";return track_insert_control_name(type,field);}
  if(mode_==UiMode::Effects && fx_page_){static const char* names[]={"THRESHOLD","RATIO","ATTACK","RELEASE","MAKEUP","MIX","KEY SOURCE",""};return index<8?names[index]:"";}
  if(mode_==UiMode::Effects){static const char* names[]={"DELAY MIX","FEEDBACK","TIME MS","REVERB MIX","DECAY","DAMP","RVB SEND","DLY SEND"};return names[index];}
  if(mode_==UiMode::Mixer || mode_==UiMode::Perform)return channel_name(index);
  if(index==0)return "TEMPO";
  if(index==1)return shift?"SOUND LOCK":t.instrument==Instrument::PlaitsMacro?"MODEL":"";
  if(index==7)return shift?"LENGTH":"NOTE";
  return instrument_control_name(t.instrument,index-2);
 }
auto Performance::editing_parameter(uint16_t id)const -> float{const ConstTrackView base=track_const(selected_);const ConstTrackView t=lock_path() && base.steps[selected_step_].sound<kPresetSlots?ConstTrackView(base,project_.sounds[base.steps[selected_step_].sound]):base;if(lock_path())for(const auto& lock:t.steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;return parameter_base(project_,t,id);}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::knob_value(unsigned index) const  -> float{if(scene_panel() && !modal_active())return index==0?scene_slot_+1:index==1?scene_bars_:0;if(composition_modal_==3)return index<8?block_fields_[index]:0;if(composition_modal_==2)return index==0?float(composition_scene_target_+1):0;if(composition_modal_)return index==0?float(variation_.kind):index==1?(variation_.kind==PatternVariation::Thin?float(variation_.density):variation_.kind==PatternVariation::Transpose?float(variation_.transpose):float(variation_.drop_track+1)):0;if(mode_==UiMode::Generate && gen_page_==5)return index==0?float(harmony_source_+1):index==1?float(selected_+1):index==2?float(harmony_mode_):0;if(mode_==UiMode::Clip && !clip_follow_page_ && shifted() && index==7)return copy_track_only_;if(twin_modal_){const float values[]={float(twin_config_.low),float(twin_config_.high),float(twin_config_.interval),float(twin_config_.velocity),float(twin_config_.hold_ms),float(twin_config_.max_ms),0,0};return index<8?values[index]:0;}if(library_catalog_controls())return index==0?float(browser_.library_offset+browser_.cursor+1):index==1?float(selected_+1):index==2?float(browser_.library_instrument):index==3?float(browser_.library_originals):0;if(step_attribute_knob(index)){const auto& s=track_const(selected_).steps[selected_step_];return index==2?float(s.accent()):float(s.slide());}if(browser_editing())return index==3 && preset_fx_editing()?float(browser_.edit.duplicate):index==2 && preset_fx_editing()?float(browser_.edit.include_fx):index==0?float(browser_.edit.cursor):0;if(input_values()){const auto& t=track_const(selected_);const float values[]={float(project_.tempo),float(t.root_note),float(scale_index(t.scale_mask)),float(keyboard_octave()),step_chord_editor()?float(t.steps[selected_step_].velocity):t.velocity_scale,float(t.steps[selected_step_].gate),float(chord_shape()),float(chord_inversion())};return index<8?values[index]:0;}if(index>=8)return 0;if(synth_core_page())return core_parameter(index)?editing_parameter(core_parameter(index)):0;if(layer_page()){if(index==0)return selected_+1;if(index==1)return layer_cursor_+1;if(index==2)return layer_pool_cursor_+1;const auto& layer=track_const(selected_).layer;if(index==7)return float(layer_edit_page_);if(layer_cursor_>=layer.count)return 0;const auto& child=layer.parts[layer_cursor_];return index==7?float(layer_edit_page_):layer_knob_value(layer_edit_page_,index,child);}if(auto target=held_model_target(index))return editing_parameter(target);if(mode_==UiMode::Mixer && audio_lane().kind!=TrackKind::Instrument && index<2)return index?audio_lane().pan:audio_lane().gain;if(audio_page())return audio_knob_value(index);if(index>=8)return 0;if(mode_==UiMode::Clip && clip_follow_page_ && index==4)return track_const(selected_).sound_override==65535?0:float(track_const(selected_).sound_override+1);if(mode_==UiMode::Clip && clip_follow_page_)return float(clip_follow_control_value(track_const(selected_).clip_follow,clip_follow_knob_control(index).action));if(mode_==UiMode::Song && song_cursor_<project_.song.length && project_.song.sections[song_cursor_].ticks && index>=4){const auto& sec=project_.song.sections[song_cursor_];return index==4?selected_+1:index==5?float(sec.ticks):index==6?sec.patterns[selected_]+1:sec.transpose;}if(mode_==UiMode::Song){const auto& s=project_.song;unsigned count=s.length?s.length:project_.chain.length;unsigned cur=count&&song_cursor_<count?song_cursor_:0;unsigned scene=s.length?(count?s.sections[cur].scene:0):(count?project_.chain.scenes[cur]:0);unsigned bars=s.length?(count?s.sections[cur].bars:0):(count?(project_.chain.follow[scene].bars?project_.chain.follow[scene].bars:project_.chain.bars):0);unsigned sb=scene<16?song_scene_bars(project_,scene):1;const float values[]={float(cur+1),float(s.loop),float(s.enabled),float(cur+1),float(scene+1),float(bars),float(sb?bars/sb:0),float(s.length && count?s.sections[cur].transpose:0)};return values[index];}
  if(source_select_ && mode_==UiMode::Synth){if(index==0)return float(source_family_index_of(source_cursor_));if(index==1)return float(source_cursor_);if(index==2)return float(browser_.library_offset+browser_.cursor+1);if(index==4)return float(track_const(selected_).root_note);if(index==5)return track_parameter(track_const(selected_),1);if(index==6)return track_parameter(track_const(selected_),2);return 0;}

  if(native_synth_page())return core_parameter(index)?editing_parameter(core_parameter(index)):0;
  if(core_parameter(index))return editing_parameter(core_parameter(index));
  if(mode_==UiMode::Effects && fx_page_==5){if(index==0)return float(chain_node_);if(index==4)return chain_key_parameter()?editing_parameter(chain_key_parameter()):0;return 0;}
  if(step_hold_edit() && index>=2 && index<=6){uint16_t id=uint16_t(32+index-2);const auto& t=track_const(selected_);for(const auto& lock:t.steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;return editing_parameter(id);}
  if(repeat_mode_)return index==0?project_.ui.arp_direction:index==1?project_.ui.arp_octaves:index==2?project_.ui.repeat_gate:index==3?unsigned(repeat_latch_):0;
  if(index<8 && shifted() && !(mode_==UiMode::Effects && fx_page_==4) && !(mode_==UiMode::Perform && (control_all_ || index==7))){uint16_t id=knob_parameter(index);if(id)for(const auto& lock:track_const(selected_).steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;}
  if(index<8 && track_const(selected_).instrument==Instrument::DrumKit){const auto& t=track_const(selected_);const auto& pad=t.kit.pads[selected_kit_pad_];const auto& e=pad.edit;const auto& step=t.kit.steps[selected_kit_pad_][selected_step_];
   if(mode_==UiMode::Pad || kit_edit_page()){const float v[]={float(mode_==UiMode::Pad?project_.tempo:selected_kit_pad_+1),float(pad.sample[0]==255?0:pad.sample[0]+1),pad.level,pad.pan,pad.filter,pad.delay_send,pad.reverb_send,float(shifted()?pad.layer_mode:pad.edit.choke)};return v[index];}
   if(mode_==UiMode::Step){const float v[]={float(project_.tempo),float(step.sample_lock==255?0:step.sample_lock+1),float(lock_path()?(step.level_lock==255?0:step.level_lock+1):step.velocity),float(lock_path()?step.microtiming:step.pitch_lock),float(lock_path()?(step.delay_lock==255?0:step.delay_lock+1):step.probability),float(lock_path()?(step.reverb_lock==255?0:step.reverb_lock+1):step.ratchet),float(step.start_lock==255?0:step.start_lock+1),float(lock_path()?(step.reverse_lock==2?0:step.reverse_lock+1):(step.filter_lock==255?0:step.filter_lock+1))};return v[index];}
   if(mode_==UiMode::Sampler){if(sampler_page_>=3)return 0;if(sampler_page_==1){const float v[]={e.start,e.end,e.speed,e.fade_ms,e.crossfade_ms,e.attack_ms,e.release_ms,float(e.mode)};return v[index];}if(sampler_page_==3){const float v[]={e.start,e.end,float(e.mode),e.speed,e.start,e.end,e.attack_ms,e.release_ms};return v[index];}if(sampler_page_==4){unsigned cur=slice_cursor_<(e.slice_count?e.slice_count:1)?slice_cursor_:0;const float v[]={float(cur+1),e.slice_count?e.markers[cur]:0,e.slice_count?e.markers[cur+1]:1,float(e.choke),float(cur+1),float(e.zone_count?(zone_vel_?e.zones[cur].velocity_low:e.zones[cur].key_low):0),float(e.zone_count?(zone_vel_?e.zones[cur].velocity_high:e.zones[cur].key_high):0),float(e.zone_count?e.zones[cur].root:60)};return v[index];}if(sampler_page_==2){const float v[]={float(selected_kit_pad_+1),float(pad.sample[1]==255?0:pad.sample[1]+1),float(pad.velocity_split),float(pad.layer_mode),float(e.choke),float(pad.muted),float(pad.reverse),float(pad.sample[0]==255?0:pad.sample[0]+1)};return v[index];}const float v[]={float(mode_==UiMode::Pad?project_.tempo:selected_kit_pad_+1),float(pad.sample[0]==255?0:pad.sample[0]+1),pad.level,pad.pan,e.speed,float(pad.reverse),float(e.choke),float(e.mode)};return v[index];}
  }
  if(mode_==UiMode::Browser){const auto& t=track_const(selected_);unsigned slot=selected_sample_slot();const auto& m=project_.assets[slot<kSampleAssets?slot:0].metadata;const float v[]={float(browser_.folder_offset+browser_.cursor+1),float(selected_+1),float(slot<kSampleAssets?m.root:0),float(slot<kSampleAssets?m.bpm:0),project_.routing.main,project_.routing.cue,project_.routing.preview,float(browser_.favorites_only)};const float midi[]={float(browser_.folder_offset+browser_.cursor+1),float(selected_+1),float(t.midi_channel+1),0,project_.routing.main,project_.routing.cue,project_.routing.preview,float(browser_.favorites_only)};return index<8?(midi_browser()?midi[index]:v[index]):0;}
  if(mode_==UiMode::Routing && routing_fx_page_ && group_send_page_){const auto& g=project_.routing.groups[group_cursor_];if(shifted() && (index==1 || index==2 || index==7)){uint16_t id=index==7?group_parallel_id(group_cursor_):group_send_id(group_cursor_,index-1);for(const auto& lock:track_const(selected_).steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;}const float v[]={float(group_cursor_+1),g.send[0],g.send[1],g.gain,float(g.output),float((g.members>>selected_)&1),float(selected_+1),g.parallel};return index<8?v[index]:0;}
  if(mode_==UiMode::Routing && routing_fx_page_){const auto& g=project_.routing.groups[group_cursor_];unsigned f=group_fx_slot_*4;if(shifted() && index>=1 && index<=4){uint16_t id=group_fx_id(group_cursor_,f+index-1);for(const auto& lock:track_const(selected_).steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;}const float v[]={float(group_cursor_+1),g.insert_fx[f],g.insert_fx[f+1],g.insert_fx[f+2],g.insert_fx[f+3],g.gain,float(g.output),float((g.members>>selected_)&1)};return index<8?v[index]:0;}
  if(mode_==UiMode::Routing){const auto& r=project_.routing;const float v[]={r.main,r.cue,r.preview,r.monitor,float(track_const(selected_).output_bus),float(r.monitor_bus),float(recording_source()),float(selected_+1)};const auto& g=r.groups[group_cursor_];const float shifted_values[]={float(group_cursor_+1),g.gain,float(g.output),float((g.members>>selected_)&1),v[4],v[5],v[6],v[7]};return index<8?(shifted()?shifted_values[index]:v[index]):0;}
  if(mode_==UiMode::Sampler && sampler_page_){const auto& t=track_const(selected_);const auto& e=t.sample_edit;if(sampler_page_==1){const float v[]={e.start,e.end,e.speed,e.fade_ms,e.crossfade_ms,e.attack_ms,e.release_ms,float(e.mode)};return v[index];}if(sampler_page_==3){const float v[]={e.start,e.end,float(e.mode),e.speed,e.start,e.end,e.attack_ms,e.release_ms};return v[index];}if(sampler_page_==4){unsigned cur=slice_cursor_<(e.slice_count?e.slice_count:1)?slice_cursor_:0;const float v[]={float(cur+1),e.slice_count?e.markers[cur]:0,e.slice_count?e.markers[cur+1]:1,float(e.choke),float(cur+1),float(e.zone_count?(zone_vel_?e.zones[cur].velocity_low:e.zones[cur].key_low):0),float(e.zone_count?(zone_vel_?e.zones[cur].velocity_high:e.zones[cur].key_high):0),float(e.zone_count?e.zones[cur].root:60)};return v[index];}unsigned slice=t.sample_slice%(e.slice_count?e.slice_count:1);const float v[]={float(shifted()?step_sample_lock_value(selected_step_,301)+1:t.sample_slice+1),e.slice_count?e.markers[slice]:0,e.slice_count?e.markers[slice+1]:1,float(e.slice_count?e.slice_count:t.sample_slices),float(e.choke),float(sample_pad_+1),float(e.pads[sample_pad_]+1),float(shifted()?step_sample_lock_value(selected_step_,302):t.sample_reverse)};return v[index];}
  bool shift=controls_[0]&0x40;const auto& t=track_const(selected_);const auto& step=t.steps[selected_step_];
  if(index>=8)return 0;

  if(mode_==UiMode::Synth && instrument_view_==3 && unsigned(t.instrument)>=unsigned(Instrument::WaveSequence) && unsigned(t.instrument)<=unsigned(Instrument::SpectralFreeze)){const auto* d=engine_page_descriptor(unsigned(t.instrument));LabTail lt=d?d->lab_tail:LabTail::None;float tail=shift?project_.tuning[tuning_note_]:lt==LabTail::SampleSlot?float(t.sample_slot+1):lt==LabTail::Fold?track_parameter(t,32):0;const float values[]={float(creative_lane_),float(creative_cell_+1),float(t.creative.value[creative_lane_][creative_cell_]),float(t.creative.length[creative_lane_]),float(t.creative.mutation),float(t.creative.follower_source),shift?float(tuning_note_):float(t.creative.follower_amount),tail};return values[index];}
  if(mode_==UiMode::Synth && wave_clock() && index==1){static const float mhz[]={4,2,1};return mhz[wave_ref_[selected_]];}
  if(mode_==UiMode::Synth && !wave_profile() && instrument_view_==0 && shift && index==0)return sound_slot_+1;
  if(vowel_page()){
   if(!vowel_ready())return 0;
   if(!vowel_voice() && index==4)return float(talk_model(vowel_fx()));
   if(!vowel_voice() && index==5)return float(talk_external(vowel_fx()));
   return vowel_target(index)?vowel_value(index):0;
  }
  if(vocoder_page() && index<3)return track_const(selected_).insert_fx[vocoder_slot_*4+1+index];
  if(recording_page()){const float values[]={float(capture_source()),project_.routing.monitor,float(resample_bars_),float(selected_+1)};return index<4?values[index]:0;}
  if(mode_==UiMode::Perform && performance_page_==4 && index<7){if(index<3)return index==0?performance_fx_amount_:index==1?morph_position():float(live_repeat_rate_)/3;if(index==5)return float(selected_step_+1);if(index==6)return float(selected_+1);uint16_t id=uint16_t(472+index-3);if(shifted())for(const auto& lock:track_const(selected_).steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;return parameter_base(project_,track_const(selected_),id);}
  if(mode_==UiMode::Perform && performance_page_==3)return index==0?track_const(selected_).mutation.amount:0;
  if(mode_==UiMode::Perform && performance_page_==1)return project_.macros[index].value;
  if(mode_==UiMode::Scene && index>=5){const auto& f=project_.chain.follow[scene_slot_];if(index==5)return scene_slot_+1;if(index==6)return shifted()?f.weight:f.bars;return shifted()?unsigned(f.condition):(f.probability==255?-1:float(f.probability));}
  if(mode_==UiMode::Step){const float values[]={float(project_.tempo),float(shift && t.instrument==Instrument::Sampler?step_sample_lock_value(selected_step_,300)+1:shift?step.sound:bounded(int(t.root_note)+int(step.note)-60,0,127)),float(step.velocity),float(step.gate),float(step.probability),float(step.ratchet),float(shift?project_.patterns[project_.active_pattern].swing:step.microtiming),float(t.length)};return values[index];}
  if(mode_==UiMode::Modulation && modulation_page_==1){const auto& a=t.automation[automation_lane_];const float values[]={float(automation_lane_+1),float(a.parameter),float(automation_cell_+1),a.values[automation_cell_],float(a.length),float(a.mode),float(a.enabled),0};return values[index];}
  if(mode_==UiMode::Modulation && modulation_page_==2){const auto& r=project_.macros[macro_index_].routes[macro_route_];if(shifted() && index==7)return r.low>r.high?1:0;const float values[]={float(macro_index_+1),float(macro_route_+1),shifted()?float(unsigned(r.source)):float(r.parameter),r.low,r.high,float(shifted()?unsigned(r.curve):unsigned(r.mode)),float(shifted()?((r.tracks>>selected_)&1):(r.tracks==0xffff)),float(r.enabled)};return values[index];}
  if(mode_==UiMode::Modulation && modulation_page_==4){const auto& n=t.nrpn[nrpn_slot_];if(index==4 || (index==3 && shifted()))for(const auto& lock:t.steps[selected_step_].locks)if(lock.enabled && lock.id==256+nrpn_slot_)return lock.value;const float values[]={float(nrpn_slot_+1),float(n.enabled),float(n.number),float(n.value),float(n.value),float(n.registered),0,0};return values[index];}
  if(mode_==UiMode::Modulation && modulation_page_==3 && shifted()){if(index==0)return midi_input_cursor_+1;if(index==1 && multitimbral())return midi_input_cursor_+1;if(index==1)return project_.midi_input_route[midi_input_cursor_]==16?0:project_.midi_input_route[midi_input_cursor_]+1;if(index==3)return t.midi_program==128?0:float(t.midi_program+1);if(index==7)return song_position();}
  if(mode_==UiMode::Modulation && modulation_page_==3){const float values[]={float(t.midi_channel+1),float(midi_cc_cursor_),float(t.midi_cc[midi_cc_cursor_]),float(t.transpose),t.velocity_scale,float(t.scale_root),float(scale_index(t.scale_mask)),float(project_.midi_clock_slave)};return values[index];}
  if(control_all_ && mode_==UiMode::Perform && index+1==control_all_parameter_)return (control_all_position_-0.5f)*2;
  if(mode_==UiMode::Settings)return setting_raw_value(setting_knob_control(index));
  if(mode_==UiMode::Project)return index==0?asset_cursor_+1:index==1?selected_+1:index==2?project_.active_pattern+1:index==3?sound_slot_+1:0;
  if(mode_==UiMode::Modulation){uint16_t ids[8];for(unsigned n=0;n<8;++n)ids[n]=modulation_parameter_id(n,track_const(selected_).lfo_sync>=.5f);return track_parameter(t,ids[index]);}
  if(synth_parameter(index))return editing_parameter(synth_parameter(index));
  int wc=wave_control(index);if(wc>=0)return float(wave_value(unsigned(wc)));
  if(mode_==UiMode::Scene)return index==0?float(project_.tempo):index==1?float(project_.chain.bars):index==2?float(project_.chain.enabled):index==3?float(project_.chain.mode):index==4?float(project_.chain.probability):0;
  if(mode_==UiMode::Sampler){const float values[]={float(t.root_note),float(t.sample_slice+1),float(t.sample_edit.slice_count?t.sample_edit.slice_count:t.sample_slices),float(t.sample_loop),float(t.sample_reverse),t.level,t.cutoff,t.drive};return values[index];}
  if(mode_==UiMode::Generate && gen_page_){
   if(gen_page_==1)return float(advanced_value(t,AdvancedGroup::Accumulator,index));
   if(gen_page_==4)return index==0?t.arp_mode:index==1?t.arp_rate:index==2?t.arp_octaves:0;
   if(gen_page_==2)return index==0?t.groove.preset:index==1?t.groove.amount:index==2?gen_cell_+1:index==3?t.groove.timing[gen_cell_]:index==4?t.groove.velocity[gen_cell_]:0;
   const auto& lane=t.lanes[gen_lane_];const float values[]={float(t.lanes_enabled),float(gen_lane_+1),float(lane.length),float(lane.direction),float(gen_cell_+1),float(lane.values[gen_cell_]),float(lane.duration[gen_cell_]),float(shift?t.speed_den:t.speed_num)};return values[index];
  }
  if(mode_==UiMode::Generate){const float values[]={float(pulses_),float(rotation_),float(step.probability),float(step.ratchet),float(step.microtiming),float(t.direction),float(shift?step.cycle_every:uint8_t(step.condition)),float(shift?step.gate:step.velocity)};return values[index];}
  if(mode_==UiMode::Effects && fx_page_==4){const auto& p=t.kit.pads[selected_kit_pad_];if(shifted() && index>=1 && index<=4){uint8_t lock=t.kit.steps[selected_kit_pad_][selected_step_].fx_lock[index-1];if(lock!=255)return index==1?float(lock):float(lock)/127;}const float v[]={float(selected_kit_pad_+1),p.insert_fx[0],p.insert_fx[1],p.insert_fx[2],p.insert_fx[3],p.delay_send,p.reverb_send,p.level};return v[index];}
  if(mode_==UiMode::Effects && fx_page_==3){uint16_t id=uint16_t(94+index);if(lock_path())for(const auto& lock:t.steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id))return lock.value;return parameter_base(project_,t,id);}
  if(mode_==UiMode::Effects && fx_page_)return index<7?parameter_base(project_,t,uint16_t((fx_page_==2?87:70)+index)):0;
  if(mode_==UiMode::Effects)return parameter_base(project_,t,index<6?uint16_t(64+index):index==6?10:5);
  if(mode_==UiMode::Mixer || mode_==UiMode::Perform)return track_parameter(t,channel_parameter(index));
  if(index==0)return project_.tempo;
  if(index==1){int local=engine_model_parameter(t.instrument);return shift?float(step.sound):local>=0?editing_parameter(engine_target(t.instrument,unsigned(local))):0;}
  if(index==7)return shift?float(t.length):float(t.root_note);
  return t.engine_parameters[index-2];
 }
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::knob_normalized(unsigned index)const  -> float{if(scene_panel() && !modal_active())return index<2?(knob_value(index)-1)/15.f:0;if(composition_modal_==3)return block_knob(index).normalized(knob_value(index));if(composition_modal_)return (composition_modal_==2?scene_destination_knob(index):variation_knob(index,variation_)).normalized(knob_value(index));if(mode_==UiMode::Generate && gen_page_==5)return harmony_knob(index).normalized(knob_value(index));if(mode_==UiMode::Clip && !clip_follow_page_ && shifted() && index==7)return knob_value(index);if(twin_modal_){if(index>=6 || twin_modal_!=1)return 0;const float lo[]={0,0,1,1,50,250},hi[]={127,127,127,127,4000,10000};return ui::clamp01((knob_value(index)-lo[index])/(hi[index]-lo[index]));}if(input_values()){if(index>=8)return 0;const float lo[]={20,0,0,-4,step_chord_editor()?1.0f:0.0f,1,0,0},hi[]={300,127,float(kScalePresets-1),4,step_chord_editor()?127.0f:2.0f,384,float(kChordShapes-1),3};return ui::clamp01((knob_value(index)-lo[index])/(hi[index]-lo[index]));}if(kit_edit_page()){const float lo[]={1,0,0,-1,0,0,0,0},hi[]={16,64,1,1,1,1,1,float(shifted()?3:16)};return ui::clamp01((knob_value(index)-lo[index])/(hi[index]-lo[index]));}if(layer_page()){float value=knob_value(index);if(index<3)return index==0?(value-1)/15:index==1?(value-1)/3:(value-1)/255;if(index==7)return value/4;const auto& layer=track_const(selected_).layer;auto d=layer_knob_control(layer_edit_page_,index,layer_cursor_<layer.count?&layer.parts[layer_cursor_]:nullptr);return (value-d.low)/(d.high-d.low);}if(auto target=held_model_target(index)){const auto* d=target_descriptor(target);return (editing_parameter(target)-d->minimum)/(d->maximum-d->minimum);}
  if(mode_==UiMode::Modulation && !shifted() && ((modulation_page_==1 && index==1) || (modulation_page_==2 && index==2))){auto engine=track_const(selected_).instrument;return ui::clamp01(float(target_index(engine,uint16_t(knob_value(index))))/float(target_count(engine)-1));}
  if(audio_page()){float v=audio_knob_value(index);if(index==0)return (v-1)/15;if(audio_lane().kind==TrackKind::Audio)return index==1?(v-1)/7:index==2?(v-1)/1023:index==5?v/2:index==6?(v+1)/2:index==7?v/kCaptureMax:0;return index==1?v/kCaptureMax:index==2?v/2:index==3?(v-1)/63:index==4?v:index==5?v/2:index==6?(v+1)/2:0;}
  if(mode_==UiMode::Song)return song_knob_control(index,song_controls()).normalized(knob_value(index));
  if(mode_==UiMode::Clip && clip_follow_page_)return index==4?knob_value(index)/float(kPresetSlots):clip_follow_knob_control(index).normalized(knob_value(index));
  if(repeat_mode_)return index==0?float(project_.ui.arp_direction)/3:index==1?float(project_.ui.arp_octaves-1)/3:index==2?float(project_.ui.repeat_gate-10)/90:index==3?float(repeat_latch_):0;
  if(index>=8)return 0;

  if(source_select_ && mode_==UiMode::Synth){if(index==6)return ui::clamp01((knob_value(index)+1)*0.5f);const float hi[]={8,float(instrument_count()-1),float(browser_.library_total?browser_.library_total:1),1,127,1,1,1};return ui::clamp01(knob_value(index)/hi[index]);}
  if(vowel_page()){
   if(index==4 || index==5)return knob_value(index)/(index==4?float(kTalkModels-1):1.f);
   const auto* range=vowel_ready() && vowel_target(index)?target_descriptor(vowel_target(index)):nullptr;
   return range?ui::clamp01((vowel_value(index)-range->minimum)/(range->maximum-range->minimum)):0;
  }
  if(vocoder_page())return index<3?ui::clamp01(knob_value(index)):0;
  if(recording_page()){const float limits[]={float(kCaptureMax),1,4,16};return index<4?knob_value(index)/limits[index]:0;}
  if(mode_==UiMode::Perform && performance_page_==4 && index<7){const float hi[]={1,1,1,13,1,float(kSteps),16};return ui::clamp01(knob_value(index)/hi[index]);}
  if(track_const(selected_).instrument==Instrument::DrumKit && (mode_==UiMode::Pad || mode_==UiMode::Step || mode_==UiMode::Sampler)){float lo=0,hi=1;if(mode_==UiMode::Pad){const float low[]={20,0,0,-1,0,0,0,0},high[]={300,64,1,1,1,1,1,float(shifted()?3:16)};lo=low[index];hi=high[index];}else if(mode_==UiMode::Step){const float low[]={20,0,0,-48,0,float(shifted()?0:1),0,0},high[]={300,64,float(shifted()?128:127),48,float(shifted()?128:100),float(shifted()?128:8),255,float(shifted()?2:128)};lo=low[index];hi=high[index];}else if(sampler_page_==1){const float high[]={1,1,8,100,100,2000,4000,3};hi=high[index];}else if(sampler_page_==2){const float low[]={1,0,0,0,0,0,0,0},high[]={16,64,127,3,16,1,1,64};lo=low[index];hi=high[index];}else if(sampler_page_==3){const float high[]={1,1,3,8,1,1,2000,4000};hi=high[index];}else if(sampler_page_==4){const float low[]={1,0,0,0,1,0,0,0},high[]={64,1,1,16,64,127,127,127};lo=low[index];hi=high[index];}else{const float low[]={1,0,0,-1,0.0625f,0,0,0},high[]={16,64,1,1,8,1,16,3};lo=low[index];hi=high[index];}return ui::clamp01((knob_value(index)-lo)/(hi-lo));}
  if(mode_==UiMode::Effects && fx_page_==5){if(index==0)return float(chain_node_)/3;if(index==4 && chain_key_parameter()){const auto* d=target_descriptor(chain_key_parameter());return ui::clamp01((knob_value(index)-d->minimum)/(d->maximum-d->minimum));}return 0;}
  if(mode_==UiMode::Effects && fx_page_==4){float v=knob_value(index);return index==0?(v-1)/15:index==1?v/(kFxCount-1):v;}
  if(mode_==UiMode::Effects && fx_page_==3){const auto* d=target_descriptor(uint16_t(94+index));return ui::clamp01((knob_value(index)-d->minimum)/(d->maximum-d->minimum));}
  if(mode_==UiMode::Effects && fx_page_ && index<7){const auto* d=target_descriptor(uint16_t((fx_page_==2?87:70)+index));return ui::clamp01((knob_value(index)-d->minimum)/(d->maximum-d->minimum));}
  if(mode_==UiMode::Synth && instrument_view_==3 && (unsigned(track_const(selected_).instrument)>=unsigned(Instrument::WaveSequence) && unsigned(track_const(selected_).instrument)<=unsigned(Instrument::SpectralFreeze))){const float lo[]={0,1,0,1,0,0,-100,0},hi[]={5,8,127,8,100,16,100,64};const auto* d=engine_page_descriptor(unsigned(track_const(selected_).instrument));LabTail lt=d?d->lab_tail:LabTail::None;if(index==6 && shifted())return ui::clamp01(knob_value(index)/11);if(index==7){if(shifted())return ui::clamp01((knob_value(index)+100)/200);if(lt==LabTail::Fold)return ui::clamp01(knob_value(index));}return ui::clamp01((knob_value(index)-lo[index])/(hi[index]-lo[index]));}
  if(mode_==UiMode::Diagnostics)return 0;
  if(mode_==UiMode::Sampler && sampler_page_==1){const float hi[]={1,1,8,100,100,2000,4000,3};return ui::clamp01(knob_value(index)/hi[index]);}
  if(mode_==UiMode::Sampler && sampler_page_==2){const float hi[]={64,1,1,64,16,16,64,1};return ui::clamp01(knob_value(index)/hi[index]);}   if(mode_==UiMode::Sampler && sampler_page_==3){const float hi[]={1,1,3,8,1,1,2000,4000};return ui::clamp01(knob_value(index)/hi[index]);}   if(mode_==UiMode::Sampler && sampler_page_==4){const float hi[]={64,1,1,16,64,127,127,127};return ui::clamp01(knob_value(index)/hi[index]);}
  if(library_catalog_controls())return index==0?ui::clamp01(knob_value(index)/float(browser_.library_total?browser_.library_total:1)):index==1?float(selected_+1)/16:index==2?float(unsigned(browser_.library_instrument))/float(instrument_count()-1):index==3?float(browser_.library_originals):0;
  if(mode_==UiMode::Browser){const float hi[]={float(browser_.folder_total?browser_.folder_total:browser_.count?browser_.count:1),16,float(midi_browser()?16:127),300,1,1,1,1};return ui::clamp01(knob_value(index)/hi[index]);}
  if(mode_==UiMode::Routing && routing_fx_page_ && group_send_page_){const float hi[]={8,1,1,1,3,1,16,1};return ui::clamp01(knob_value(index)/hi[index]);}
  if(mode_==UiMode::Routing && routing_fx_page_){const float hi[]={8,float(kFxCount-1),1,1,1,1,3,1};return ui::clamp01(knob_value(index)/hi[index]);}
  if(mode_==UiMode::Routing && !routing_fx_page_ && index==6)return recording_source_control(recording_controls()).normalized(knob_value(index));
  if(mode_==UiMode::Routing){const float hi[]={1,1,1,1,3,3,52,16};const float shifted_hi[]={8,1,3,1,3,3,52,16};return ui::clamp01(knob_value(index)/(shifted()?shifted_hi[index]:hi[index]));}
  if(mode_==UiMode::Synth && wave_clock() && index==1)return float(wave_ref_[selected_])/2;
  float value=knob_value(index),minimum=0,maximum=1;bool shift=controls_[0]&0x40;
  if(step_attribute_knob(index))return value;
  if(shift && index==1 && !__builtin_strcmp(knob_label(index),"SOUND LOCK"))
   return value==kNoPreset?0.f:ui::clamp01((value+1)/float(kPresetSlots));
  if(mode_==UiMode::Step){const float lows[]={20,0,0,1,0,1,float(shift?0:-192),1},highs[]={300,127,127,384,100,8,float(shift?100:192),float(kSteps)};minimum=lows[index];maximum=highs[index];if(shift && index==1 && track_const(selected_).instrument==Instrument::Sampler)maximum=64;}
  else if(mode_==UiMode::Synth && !wave_profile() && instrument_view_==0 && shift && index==0){minimum=1;maximum=16;}
  else if(mode_==UiMode::Perform && performance_page_==3)maximum=100;
  else if(mode_==UiMode::Perform && performance_page_==1)maximum=1;
  else if(mode_==UiMode::Modulation && modulation_page_==4){minimum=index==0?1:0;maximum=index==0?4:index==1 || index==5?1:16383;}
  else if(mode_==UiMode::Modulation && modulation_page_==3 && shifted() && index==7)return float(song_position())/16383;
  if(mode_==UiMode::Modulation && modulation_page_==4){minimum=index==0?1:0;maximum=index==0?4:index==1 || index==5?1:16383;}
  else if(mode_==UiMode::Modulation && modulation_page_==3 && shifted() && index<2){minimum=index==0?1:0;maximum=16;}
  else if(mode_==UiMode::Modulation && modulation_page_){minimum=0;maximum=127;if(index==0 || (modulation_page_==2 && index==1)){minimum=1;maximum=modulation_page_==1?2:index==0 && modulation_page_==2?8:modulation_page_==3?16:kMacroRoutes;}if(modulation_page_==1){const auto& a=track_const(selected_).automation[automation_lane_];if(index==3){auto* d=target_descriptor(a.parameter);minimum=a.mode==LayerMode::Add?-(d->maximum-d->minimum):a.mode==LayerMode::Multiply?0:d->minimum;maximum=a.mode==LayerMode::Multiply?2:a.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;}if(index==2 || index==4){minimum=1;maximum=float(kAutomationSteps);}if(index==5)maximum=2;if(index==6)maximum=1;}if(modulation_page_==3 && index==6)maximum=float(kScalePresets);if(modulation_page_==2){const auto& r=project_.macros[macro_index_].routes[macro_route_];if(index==3 || index==4){const auto* d=target_descriptor(r.parameter);minimum=r.mode==LayerMode::Add?-(d->maximum-d->minimum):r.mode==LayerMode::Multiply?0:d->minimum;maximum=r.mode==LayerMode::Multiply?2:r.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;}if(index==2 && shifted())maximum=4;if(index==5)maximum=shifted()?3:2;if(index>=6)maximum=1;}}
  else if(synth_parameter(index)){const auto* d=target_descriptor(synth_parameter(index));minimum=d->minimum;maximum=d->maximum;}
  else if(core_parameter(index)){const auto* d=target_descriptor(core_parameter(index));minimum=d->minimum;maximum=d->maximum;}
  else if(mode_==UiMode::Settings){unsigned id=setting_knob_control(index);maximum=id>=5 && id<=10?kDeviceControls[id-5].maximum:id==1?float(ui::Theme::kCount-1):id==14?float(kNetLatencyMaxMs):id==0 || id==3?2:1;minimum=id>=5 && id<=10?kDeviceControls[id-5].minimum:0;}
  else if(mode_==UiMode::Project){minimum=1;maximum=index==0?64:index==3?kPresetSlots:16;}
  else if(mode_==UiMode::Modulation){uint16_t ids[8];for(unsigned n=0;n<8;++n)ids[n]=modulation_parameter_id(n,track_const(selected_).lfo_sync>=.5f);const auto* d=target_descriptor(ids[index]);minimum=d->minimum;maximum=d->maximum;}
  else if(control_all_ && mode_==UiMode::Perform && index+1==control_all_parameter_){minimum=-1;maximum=1;}
  else if(wave_control(index)>=0)maximum=float(wave_max(unsigned(wave_control(index))));
  else if(mode_==UiMode::Scene){if(index==0){minimum=20;maximum=300;}else if(index==1){minimum=1;maximum=16;}else if(index==3)maximum=2;else if(index==4)maximum=100;}
  else if(mode_==UiMode::Mixer && index==0 && audio_lane().kind!=TrackKind::Instrument)maximum=2;
  else if(mode_==UiMode::Mixer || mode_==UiMode::Perform){uint16_t id=uint16_t(index+1);auto* p=target_descriptor(id);minimum=p->minimum;maximum=p->maximum;}
  else if(mode_==UiMode::Effects){maximum=index==1?0.95f:index==2?1000:1;}
  else if(mode_==UiMode::Sampler){maximum=index==0?127:index==1 || index==2?64:1;}
  else if(mode_==UiMode::Generate && gen_page_){int lo,hi;generate_range(index,lo,hi);minimum=float(lo);maximum=float(hi);}
  else if(mode_==UiMode::Generate){const float maxima[]={float(kSteps),float(kSteps),100,8,192,2,float(shift?16:5),float(shift?384:127)};maximum=maxima[index];if(index==4)minimum=-192;}
  else {if(index==0){minimum=20;maximum=300;}else if(index==1){maximum=shift?15:23;}else if(index==7)maximum=shift?float(kSteps):127;}
  float normalized=(value-minimum)/(maximum-minimum);return normalized<0?0:normalized>1?1:normalized;
 }
auto Performance::kit_knob(unsigned index,int change) -> bool{
  const auto& t=track_const(selected_);unsigned pad_index=selected_kit_pad_;
  if(mode_==UiMode::Step){if(index==0){Command after{CommandType::SetTempo,0,0,uint16_t(bounded(int(project_.tempo)+change,20,300))},before=after;before.value=project_.tempo;return edit(after,before);}auto s=t.kit.steps[pad_index][selected_step_];switch(index){case 1:{int value=bounded(int(s.sample_lock==255?0:s.sample_lock+1)+change,0,64);s.sample_lock=value?uint8_t(value-1):255;break;}case 2:if(lock_path()){int value=bounded(int(s.level_lock==255?0:s.level_lock+1)+change,0,128);s.level_lock=value?uint8_t(value-1):255;}else s.velocity=uint8_t(bounded(int(s.velocity)+change*4,0,127));break;case 3:if(lock_path())s.microtiming=int8_t(snap_center(int(s.microtiming),bounded(int(s.microtiming)+change,-48,48)));else s.pitch_lock=int8_t(snap_center(int(s.pitch_lock),bounded(int(s.pitch_lock)+change,-48,48)));break;case 4:if(lock_path()){int value=bounded(int(s.delay_lock==255?0:s.delay_lock+1)+change,0,128);s.delay_lock=value?uint8_t(value-1):255;}else s.probability=uint8_t(bounded(int(s.probability)+change*5,0,100));break;case 5:if(lock_path()){int value=bounded(int(s.reverb_lock==255?0:s.reverb_lock+1)+change,0,128);s.reverb_lock=value?uint8_t(value-1):255;}else s.ratchet=uint8_t(bounded(int(s.ratchet)+change,1,8));break;case 6:{int value=bounded(int(s.start_lock==255?0:s.start_lock+1)+change*2,0,255);s.start_lock=value?uint8_t(value-1):255;break;}case 7:if(lock_path()){int value=bounded(int(s.reverse_lock==2?0:s.reverse_lock+1)+change,0,2);s.reverse_lock=value?uint8_t(value-1):2;}else{int value=bounded(int(s.filter_lock==255?0:s.filter_lock+1)+change*2,0,128);s.filter_lock=value?uint8_t(value-1):255;}break;}return set_kit_step(pad_index,selected_step_,s);}
  auto p=t.kit.pads[pad_index];if((mode_==UiMode::Pad || kit_edit_page()) && index>=2 && index<=6){uint16_t id=kit_mix_parameter_id(pad_index,index-2);const auto* d=target_descriptor(id);return set_parameter(id,clamp_parameter(id,track_parameter(t,id)+change*d->step));}if(kit_edit_page() && !index)return select_kit_pad(unsigned(bounded(int(pad_index)+change,0,15)));if(mode_==UiMode::Pad || kit_edit_page()){switch(index){case 0:{Command after{CommandType::SetTempo,0,0,uint16_t(bounded(int(project_.tempo)+change,20,300))},before=after;before.value=project_.tempo;return edit(after,before);}case 1:{int value=bounded(int(p.sample[0]==255?0:p.sample[0]+1)+change,0,64);p.sample[0]=value?uint8_t(value-1):255;break;}case 2:p.level=ui::clamp01(p.level+change*0.02f);break;case 3:p.pan=fmaxf(-1.0f,fminf(1.0f,p.pan+change*0.04f));break;case 4:p.filter=ui::clamp01(p.filter+change*0.02f);break;case 5:p.delay_send=ui::clamp01(p.delay_send+change*0.02f);break;case 6:p.reverb_send=ui::clamp01(p.reverb_send+change*0.02f);break;case 7:if(shifted())p.layer_mode=uint8_t(bounded(int(p.layer_mode)+change,0,3));else p.edit.choke=uint8_t(bounded(int(p.edit.choke)+change,0,16));break;}return set_kit_pad(pad_index,p);}
  if(mode_!=UiMode::Sampler)return false;
  if(sampler_page_==1){auto& e=p.edit;switch(index){case 0:e.start=fmaxf(0.0f,fminf(e.end-0.0001f,e.start+change*0.002f));break;case 1:e.end=fmaxf(e.start+0.0001f,fminf(1.0f,e.end+change*0.002f));break;case 2:e.speed=fmaxf(0.0625f,fminf(8.0f,e.speed+change*0.05f));break;case 3:e.fade_ms=fmaxf(0.0f,fminf(100.0f,e.fade_ms+change));break;case 4:e.crossfade_ms=fmaxf(0.0f,fminf(100.0f,e.crossfade_ms+change));break;case 5:e.attack_ms=fmaxf(0.0f,fminf(2000.0f,e.attack_ms+change*5));break;case 6:e.release_ms=fmaxf(0.0f,fminf(4000.0f,e.release_ms+change*5));break;case 7:e.mode=SampleMode(bounded(int(e.mode)+change,0,4));break;}return set_kit_pad(pad_index,p);}
  if(sampler_page_==2){switch(index){case 0:{Command after{CommandType::SetTempo,0,0,uint16_t(bounded(int(project_.tempo)+change,20,300))},before=after;before.value=project_.tempo;return edit(after,before);}case 1:{int value=bounded(int(p.sample[1]==255?0:p.sample[1]+1)+change,0,64);p.sample[1]=value?uint8_t(value-1):255;break;}case 2:p.velocity_split=uint8_t(bounded(int(p.velocity_split)+change,0,127));break;case 3:p.layer_mode=uint8_t(bounded(int(p.layer_mode)+change,0,3));break;case 4:p.edit.choke=uint8_t(bounded(int(p.edit.choke)+change,0,16));break;case 5:p.muted=change>0;break;case 6:p.reverse=change>0;break;case 7:{int value=bounded(int(p.sample[0]==255?0:p.sample[0]+1)+change,0,64);p.sample[0]=value?uint8_t(value-1):255;break;}}return set_kit_pad(pad_index,p);}
  if(index==2 || index==3){uint16_t id=kit_mix_parameter_id(pad_index,index-2);return set_parameter(id,clamp_parameter(id,track_parameter(t,id)+change*target_descriptor(id)->step));}
  switch(index){case 0:{Command after{CommandType::SetTempo,0,0,uint16_t(bounded(int(project_.tempo)+change,20,300))},before=after;before.value=project_.tempo;return edit(after,before);}case 1:{int value=bounded(int(p.sample[0]==255?0:p.sample[0]+1)+change,0,64);p.sample[0]=value?uint8_t(value-1):255;break;}case 2:p.level=ui::clamp01(p.level+change*0.02f);break;case 3:p.pan=fmaxf(-1.0f,fminf(1.0f,p.pan+change*0.04f));break;case 4:p.edit.speed=fmaxf(0.0625f,fminf(8.0f,p.edit.speed+change*0.05f));break;case 5:p.reverse=change>0;break;case 6:p.edit.choke=uint8_t(bounded(int(p.edit.choke)+change,0,16));break;case 7:p.edit.mode=SampleMode(bounded(int(p.edit.mode)+change,0,4));break;}return set_kit_pad(pad_index,p);
 }
auto Performance::knob_reset_target(unsigned index)const -> ParameterTarget{uint16_t id=knob_parameter(index);return !id?0:lock_path()?lock_target(selected_step_,id):bind_parameter_target(track_const(selected_).instrument,id);}
auto Performance::knob_reset_available(unsigned index)const -> bool{if(index>=8 || modal_active())return false;uint16_t id=knob_reset_target(index);return id && !unavailable_target(id) && target_descriptor(id) && valid_target(id,target_descriptor(id)->initial);}
auto Performance::reset_touched_knobs() -> bool{bool touched=false,ok=true;EditGroup edit_group(*this);for(unsigned i=0;i<8;++i)if(knob_touched(i) && knob_reset_available(i)){touched=true;ok=(lock_path() && !source_select_ && !(mode_==UiMode::Pad && track_const(selected_).instrument==Instrument::DrumKit)?set_lock(selected_step_,knob_reset_target(i),target_descriptor(knob_reset_target(i))->initial):set_parameter(knob_reset_target(i),target_descriptor(knob_reset_target(i))->initial))&&ok;}return edit_group.finish(touched && ok);}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::knob(unsigned index,int16_t delta)  -> bool{if(help_chord_)return true;if(transfer_view_.active)return false;NavigationScope navigation_scope(*this);
  if(index>=8 || !*knob_label(index)) return false;
  if(composition_modal_)return composition_knob(index,delta);
  if(twin_modal_==1){int change=delta/1000;if(!change && delta)change=delta>0?1:-1;if(!change)return false;switch(index){case 0:twin_config_.low=uint8_t(bounded(int(twin_config_.low)+change,0,127));break;case 1:twin_config_.high=uint8_t(bounded(int(twin_config_.high)+change,0,127));break;case 2:twin_config_.interval=uint8_t(bounded(int(twin_config_.interval)+change,1,127));break;case 3:twin_config_.velocity=uint8_t(bounded(int(twin_config_.velocity)+change,1,127));break;case 4:twin_config_.hold_ms=uint16_t(bounded(int(twin_config_.hold_ms)+change*50,50,4000));break;case 5:twin_config_.max_ms=uint16_t(bounded(int(twin_config_.max_ms)+change*250,250,10000));break;default:return false;}dirty_=true;return true;}
  if(modal_active() && !browser_editing() && !(modal_.owner==ModalOwner::Stretch && stretch_modal()==1))return false;
  struct MotionScope {bool& flag;~MotionScope(){flag=false;}} motion_scope{center_snap_};
  center_snap_=(delta>=-1000 && delta<=1000 && (!knob_motion_ms_[index] || now_ms_-knob_motion_ms_[index]>=40));if(delta)knob_motion_ms_[index]=now_ms_;
  if(delta){knob_overlay_until_[index]=now_ms_+1200;knob_turn_until_[index]=now_ms_+120;}
  if(browser_editing()){knob_overlay_until_[index]=now_ms_+1200;accum_[index]+=delta;int amount=accum_[index]/1000;accum_[index]-=amount*1000;if(!amount)return true;if(index==3 && preset_fx_editing()){browser_.edit.duplicate=amount>0;dirty_=true;return true;}if(index==2 && preset_fx_editing()){browser_.edit.include_fx=amount>0;dirty_=true;return true;}if(index==0){unsigned len=0;while(browser_.edit.name[len])++len;browser_.edit.cursor=unsigned(bounded(int(browser_.edit.cursor)+amount,0,int(len)));dirty_=true;return true;}return index==1?browser_edit_character(amount):true;}
  accum_[index]+=delta; if(accum_[index]>1000000) accum_[index]=1000000; if(accum_[index]<-1000000) accum_[index]=-1000000; int change=accum_[index]/1000; if(!change) return true; if((controls_[5]&0x04)!=0){accum_[index]=0;uint16_t id=knob_parameter(index);if(id)return erase_parameter_data(id);return false;}
  if(mode_==UiMode::Step && tracker_view_)follow_display_=false;
  if(stretch_modal_==1){if(index==0){stretch_ratio_pct_=uint16_t(bounded(int(stretch_ratio_pct_)+change*5,50,200));stretch_format();accum_[index]-=change*1000;dirty_=true;}return true;}if(stretch_modal_==2)return true;if(repeat_mode_){bool handled=false;bool ok=extra_knob(index,change,handled);accum_[index]-=change*1000;dirty_=true;return ok;}
  if(vowel_page()){
   if(vowel_ready() && !vowel_voice() && (index==4 || index==5)){
    const unsigned type=vowel_fx();
    const unsigned model=bounded(int(talk_model(type))+(index==4?change:0),0,int(kTalkModels-1));
    const bool external=index==5?change>0:talk_external(type);
    const unsigned next=talk_type(model,external);
    accum_[index]-=change*1000;
    return next==type || set_parameter(94+4*vocoder_slot_,float(next));
   }
   if(!vowel_ready() || !vowel_target(index)){accum_[index]=0;return false;}
   const auto id=vowel_target(index);const auto* d=target_descriptor(id);
   if(!d)return false;
   float value=clamp_target(id,vowel_value(index)+change*(d->maximum-d->minimum)*.02f);
   accum_[index]-=change*1000;
   return lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);
  }
  if(vocoder_page()){
   if(index>=3 || !vocoder_ready())return false;
   const float old=knob_value(index);
   const unsigned choices=index==0?3:4;
   const float next=index==2?ui::clamp01(old+change*.02f):float(bounded(int(fx_choice_index(old,choices))+change,0,int(choices-1)))/float(choices-1);
   const bool ok=set_parameter(uint16_t(95+vocoder_slot_*4+index),next);
   if(ok)accum_[index]-=change*1000;
   return ok;
  }
  if(recording_page()){
   accum_[index]-=change*1000;
   if(index==0){
    const auto control=recording_source_control(recording_controls());
    if(!control.enabled)return false;
    const auto source=uint8_t(control.adjusted(capture_source(),change));
    if(source==capture_source())return true;
    Command after{CommandType::SetRouting,0,0,0},before=after;
    before.routing=after.routing=project_.routing;
    after.routing.capture_bus=source;
    return edit(after,before);
   }
   if(index==3)return select_track(unsigned(bounded(int(selected_)+change,0,15)));
   if(index==2 && !recording_configuration_locked(recording_controls())){resample_bars_=uint8_t(bounded(int(resample_bars_)+change,1,4));dirty_=true;return true;}
   if(index!=1)return false;
   Command after{CommandType::SetRouting,0,0,0},before=after;
   before.routing=after.routing=project_.routing;
   after.routing.monitor=ui::clamp01(after.routing.monitor+change*.02f);
   return edit(after,before);
  }
  {unsigned count=fx_knob_control(index).count;if(count>1){float value=float(bounded(int(fx_choice_index(knob_value(index),count))+change,0,int(count)-1))/float(count-1);uint16_t id=knob_parameter(index);bool ok=id && (lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value));if(ok){accum_[index]-=change*1000;dirty_=true;}return ok;}}
  if(library_catalog_controls()){accum_[index]-=change*1000;if(index==0)return move_preset_library(change);if(index==1)return select_track(unsigned(bounded(int(selected_)+change,0,15)));if(index==2 && !browser_.library_kits && !file_action_pending()){browser_.library_delta=int(step_engine_display(browser_.library_instrument,change));return request_file(FileAction::LibraryEngine);}if(index==3 && (change>0)!=browser_.library_originals)return request_file(FileAction::LibraryOriginals);return false;}
  if(input_values()){bool ok=false;const auto& t=track_const(selected_);if(index==1){ok=input_root(int(t.root_note)+change);if(ok){accum_[index]-=change*1000;dirty_=true;}return ok;}if(index==4 && !step_chord_editor()){Command after{CommandType::SetVelocityScale,selected_,0,0},before=after;before.scalar=t.velocity_scale;after.scalar=fminf(2,fmaxf(0,t.velocity_scale+change*.02f));ok=edit(after,before);accum_[index]-=change*1000;return ok;}if(index==5 && !step_chord_editor()){accum_[index]-=change*1000;return false;}if(index==2)ok=input_scale(change);else if(index==3)ok=input_octave(change);else if(index>=6){if(mode_!=UiMode::Chord){accum_[index]-=change*1000;return true;}ok=input_shape(change,index==7);}else{Command after{CommandType::SetTempo,0,0,uint16_t(bounded(int(project_.tempo)+change,20,300))},before=after;before.value=project_.tempo;if(index==1){after.type=before.type=CommandType::SetNote;after.track=before.track=selected_;after.value=uint16_t(bounded(int(t.root_note)+change,0,127));before.value=t.root_note;}if(index==4 || index==5){after.type=before.type=index==4?CommandType::SetVelocity:CommandType::SetGate;after.track=before.track=selected_;after.step=before.step=selected_step_;before.value=index==4?t.steps[selected_step_].velocity:t.steps[selected_step_].gate;after.value=uint16_t(bounded(int(before.value)+change,index==4?1:1,index==4?127:384));}ok=edit(after,before);}if(ok){accum_[index]-=change*1000;dirty_=true;}return ok;}
  if(mode_==UiMode::Perform && performance_page_==4 && index>=3 && index<=6){bool ok=true;if(index==5){selected_step_=uint8_t(bounded(int(selected_step_)+change,0,kSteps-1));}else if(index==6)ok=select_track(unsigned(bounded(int(selected_)+change,0,15)));else{uint16_t id=uint16_t(472+index-3);float value=clamp_parameter(id,knob_value(index)+change*(index==3?1.0f:0.02f));ok=lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);}if(ok){accum_[index]-=change*1000;dirty_=true;}return ok;}
  if(mode_==UiMode::Perform && performance_page_==4 && index<3){if(index==2){live_repeat_rate_=uint8_t(bounded(int(live_repeat_rate_)+change,0,3));accum_[index]-=change*1000;dirty_=true;return true;}bool ok=index==0?set_performance_fx(performance_fx_mode_,ui::clamp01(performance_fx_amount_+change*0.02f),performance_fx_latched_):morph(ui::clamp01(morph_position()+change*0.02f));if(ok)accum_[index]-=change*1000;return ok;}
  if(track_const(selected_).instrument==Instrument::DrumKit && (mode_==UiMode::Pad || mode_==UiMode::Step || mode_==UiMode::Sampler || kit_edit_page())){bool ok=kit_knob(index,change);if(ok){accum_[index]-=change*1000;dirty_=true;}return ok;}
  if(layer_page()){bool ok=layer_knob(index,change);accum_[index]-=change*1000;dirty_=true;return ok;}
  if(source_select_ && mode_==UiMode::Synth){bool ok=source_knob(index,change);accum_[index]-=change*1000;dirty_=true;return ok;}
  if(native_synth_page() && !core_parameter(index)){accum_[index]-=change*1000;return false;}
  bool handled=false;bool ok=extra_knob(index,change,handled);if(handled){accum_[index]-=change*1000;dirty_=true;return ok;}
  if(mode_==UiMode::Synth && wave_clock() && index==1){wave_ref_[selected_]=uint8_t(bounded(int(wave_ref_[selected_])+change,0,2));sn_ref_armed_=false;accum_[index]-=change*1000;dirty_=true;return true;}
  if(synth_parameter(index)){uint16_t id=synth_parameter(index);const auto* d=target_descriptor(id);float value=editing_parameter(id)+change*d->step;if(value<d->minimum)value=d->minimum;if(value>d->maximum)value=d->maximum;ok=lock_path() && !sound_attribute_target(id)?set_lock(selected_step_,id,value):set_parameter(id,value);}
  else if(core_parameter(index)){uint16_t id=core_parameter(index);const auto* d=target_descriptor(id);float value=editing_parameter(id)+change*d->step;if(value<d->minimum)value=d->minimum;if(value>d->maximum)value=d->maximum;ok=lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);}
  else if(mode_==UiMode::Synth && !wave_profile() && instrument_view_==2 && index!=7){accum_[index]-=change*1000;return false;}
  else if(mode_==UiMode::Settings){if(index!=0){accum_[index]-=change*1000;return false;}int value=int(knob_value(index))+change;unsigned control=setting_knob_control(index);if(control==0)settings_.motion=ui::Motion(bounded(value,0,2));else if(control==1){auto d=device_;d.theme=uint8_t(bounded(value,0,int(ui::Theme::kCount)-1));ok=set_device_settings(d);accum_[index]-=change*1000;return ok;}else if(control==2)settings_.pixel_order=uint8_t(bounded(value,0,1));else if(control==3)settings_.strip=ui::StripProfile(bounded(value,0,2));else if(control==4)settings_.preview565=change>0;else if(control==12){system_space_unit_=uint8_t(bounded(value,0,1));ok=true;}else if((control>=5 && control<=10) || control==13 || control==14){auto d=device_;if(control==5)d.screen=uint8_t(bounded(int(d.screen)+change*5,20,100));if(control==6)d.led=uint8_t(bounded(value,1,3));if(control==7)d.velocity=uint8_t(bounded(value,0,2));if(control==8)d.input_db=int8_t(bounded(value,-24,24));if(control==9)d.tuner_source=uint8_t(bounded(value,0,2));if(control==10)d.local=change>0;if(control==13)d.network_midi=change>0;if(control==14)d.net_latency_ms=uint8_t(bounded(value,0,int(kNetLatencyMaxMs)));ok=set_device_settings(d);accum_[index]-=change*1000;return ok;}else{accum_[index]-=change*1000;return false;}ok=true;}
  else if(mode_==UiMode::Project){if(index==0){asset_cursor_=uint8_t(bounded(int(asset_cursor_)+change,0,63));ok=true;}else if(index==1)ok=select_track(unsigned(bounded(int(selected_)+change,0,15)));else if(index==2)ok=select_pattern(unsigned(bounded(int(project_.active_pattern)+change,0,15)));else if(index==3){sound_slot_=uint8_t(bounded(int(sound_slot_)+change,0,kPresetSlots-1));ok=true;}else{accum_[index]-=change*1000;return false;}}
  else if(mode_==UiMode::Modulation){uint16_t ids[8];for(unsigned n=0;n<8;++n)ids[n]=modulation_parameter_id(n,track_const(selected_).lfo_sync>=.5f);uint16_t id=ids[index];const auto* d=target_descriptor(id);float value=editing_parameter(id)+change*(id==8?0.1f:(id==11 || id==12)?1.0f:0.02f);if(value<d->minimum)value=d->minimum;if(value>d->maximum)value=d->maximum;ok=lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);}
  else if(control_all_ && mode_==UiMode::Perform){uint16_t id=uint16_t(index+1);float position=(id==control_all_parameter_?control_all_position_:0.5f)+change*0.02f;if(position<0)position=0;if(position>1)position=1;Command c{CommandType::SetControlAll,0,0,1};c.parameter=id;c.scalar=(position-0.5f)*2;ok=send(c);if(ok){control_all_parameter_=id;control_all_position_=position;}}
  else if(wave_control(index)>=0){unsigned item=unsigned(wave_control(index));unsigned cc=item<4?16+item:20+item-4;int value=int(wave_value(item))+change;if(value<0)value=0;if(value>int(wave_max(item)))value=int(wave_max(item));unsigned raw=item==9?(value?127:0):unsigned(value);if(lock_path())ok=set_lock(selected_step_,uint16_t(128+cc),float(raw));else ok=set_parameter(uint16_t(128+cc),float(raw));}
  else if(mode_==UiMode::Scene && index>=1){if(index==1){int bars=int(project_.chain.bars)+change;if(bars<1)bars=1;if(bars>16)bars=16;ok=chain_bars(unsigned(bars));}else if(index==2)ok=chain_enabled(change>0);else if(index==3)ok=follow(FollowMode(bounded(int(project_.chain.mode)+change,0,2)),project_.chain.probability);else if(index==4)ok=follow(project_.chain.mode,unsigned(bounded(int(project_.chain.probability)+change*5,0,100)));else{accum_[index]-=change*1000;return false;}}
  else if(mode_==UiMode::Sampler) {
   const auto& t=track(selected_);
   if(index>=1 && index<=4){int slices=t.sample_edit.slice_count?t.sample_edit.slice_count:t.sample_slices,slice=t.sample_slice;bool loop=t.sample_loop,reverse=t.sample_reverse;if(index==1)slice+=change;if(index==2)slices+=change;if(slices<1)slices=1;if(slices>64)slices=64;if(slice<0)slice=0;if(slice>=slices)slice=slices-1;if(index==3)loop=change>0;if(index==4)reverse=change>0;if(index==2 && t.sample_edit.slice_count){auto e=t.sample_edit;e.slice_count=uint8_t(slices);for(unsigned i=0;i<=unsigned(slices);++i)e.markers[i]=float(i)/slices;for(unsigned i=0;i<16;++i)e.pads[i]%=uint8_t(slices);ok=sample_edit(e);}else ok=set_sample_region(unsigned(slice),unsigned(slices),loop,reverse);}
   else if(index==0){int value=int(t.root_note)+change;if(value<0)value=0;if(value>127)value=127;Command after{CommandType::SetNote,selected_,0,uint16_t(value)},before=after;before.value=t.root_note;ok=edit(after,before);}
   else {uint16_t id=index==5?1:index==6?3:4;float value=track_parameter(t,id)+change*0.02f;if(value<0)value=0;if(value>1)value=1;ok=set_parameter(id,value);}
  } else if(mode_==UiMode::Generate && gen_page_) {
   int lo,hi;generate_range(index,lo,hi);int value=bounded(int(knob_value(index))+change,lo,hi);
   if(gen_page_==5){if(index==0){harmony_source_=uint8_t(value-1);ok=true;}else if(index==1){unsigned pattern=project_.active_pattern;ok=select_track(unsigned(value-1)) && select_pattern(pattern);}else if(index==2){harmony_mode_=HarmonyMode(value);ok=true;}else ok=false;}
   else if(gen_page_==4){const auto& t=track_const(selected_);if(index>=3){accum_[index]-=change*1000;return false;}ok=track_arp(index==0?unsigned(value):t.arp_mode,index==1?unsigned(value):t.arp_rate,index==2?unsigned(value):t.arp_octaves);}
   else if(gen_page_==1)ok=advanced(AdvancedGroup::Accumulator,index,value);
   else if(gen_page_==2){if(index==2){gen_cell_=uint8_t(value-1);ok=true;}else if(index<5)ok=advanced(AdvancedGroup::Groove,index<2?index:index-1,value,gen_cell_);else{accum_[index]-=change*1000;return false;}}
   else if(index==1){gen_lane_=uint8_t(value-1);ok=true;}
   else if(index==4){gen_cell_=uint8_t(value-1);ok=true;}
   else if(index==7){const auto& t=track(selected_);Command after{CommandType::SetSpeed,selected_,t.speed_den,t.speed_num},before=after;if(controls_[0]&0x40)after.step=uint8_t(value);else after.value=uint16_t(value);ok=edit(after,before);}
   else{unsigned key=index==0?0:1+gen_lane_*4+(index==2?0:index==3?1:index==5?2:3);ok=advanced(AdvancedGroup::Lane,key,value,gen_cell_);}
  } else if(mode_==UiMode::Generate) {
   if(index==0 || index==1) { int value=(index==0?int(pulses_):int(rotation_))+change; if(value<0)value=0; if(value>track(selected_).length)value=track(selected_).length; ok=euclidean(index==0?unsigned(value):pulses_,index==1?unsigned(value):rotation_);if(ok){if(index==0)pulses_=unsigned(value);else rotation_=unsigned(value);} }
   else {
    auto& step=track(selected_).steps[selected_step_]; Command after{CommandType::SetProbability,selected_,selected_step_,0},before=after;
    if(index==2){int value=int(step.probability)+change*5;if(value<0)value=0;if(value>100)value=100;after.value=uint16_t(value);before.value=step.probability;}
    if(index==3){after.type=before.type=CommandType::SetRatchet;int value=int(step.ratchet)+change;if(value<1)value=1;if(value>8)value=8;after.value=uint16_t(value);before.value=step.ratchet;}
    if(index==4){after.type=before.type=CommandType::SetMicrotiming;int value=step.microtiming+change*4;if(value< -192)value=-192;if(value>192)value=192;after.scalar=float(snap_center(int(step.microtiming),value));before.scalar=step.microtiming;}
    if(index==5){after.type=before.type=CommandType::SetDirection;int value=int(track(selected_).direction)+change;if(value<0)value=0;if(value>2)value=2;after.value=uint16_t(value);before.value=uint16_t(track(selected_).direction);}
    if(index==6){after.type=before.type=CommandType::SetCondition;int value=int(step.condition)+change;if(value<0)value=0;if(value>5)value=5;after.value=uint16_t(value);before.value=uint16_t(step.condition);}
    if(index==7){after.type=before.type=CommandType::SetVelocity;int value=int(step.velocity)+change*4;if(value<0)value=0;if(value>127)value=127;after.value=uint16_t(value);before.value=step.velocity;}
    if((controls_[0]&0x40) && index==6){after.type=before.type=CommandType::SetCycle;int value=int(step.cycle_every)+change;if(value<1)value=1;if(value>16)value=16;after.value=uint16_t(value);after.parameter=step.cycle_phase%after.value;before.value=step.cycle_every;before.parameter=step.cycle_phase;before.scalar=float(step.condition)+1;}
    if((controls_[0]&0x40) && index==7){after.type=before.type=CommandType::SetGate;int value=int(step.gate)+change*12;if(value<1)value=1;if(value>384)value=384;after.value=uint16_t(value);before.value=step.gate;}
    ok=edit(after,before);
   }
  } else if(mode_==UiMode::Mixer || mode_==UiMode::Perform) {
   uint16_t id=uint16_t(index+1); const auto* descriptor=target_descriptor(id); float value=editing_parameter(id)+change*(id==8?0.1f:id==2?0.04f:0.02f); if(value<descriptor->minimum) value=descriptor->minimum; if(value>descriptor->maximum) value=descriptor->maximum;
   ok=lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);
  } else if(mode_==UiMode::Effects) {
   if(fx_page_==5){if(index==0){chain_node_=uint8_t(bounded(int(chain_node_)+change,0,3));accum_[index]-=change*1000;dirty_=true;return true;}if(index==4){uint16_t id=chain_key_parameter();if(!id){accum_[index]-=change*1000;return false;}const auto* d=target_descriptor(id);float current=editing_parameter(id);float value=id==94 || id==98?float(next_insert_type(unsigned(current),change)):clamp_parameter(id,current+change*d->step);bool ok=lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);if(ok)accum_[index]-=change*1000;return ok;}accum_[index]-=change*1000;return false;}
   if(fx_page_==4){if(track_const(selected_).instrument!=Instrument::DrumKit){accum_[index]-=change*1000;return false;}if(index==0){select_kit_pad(unsigned(bounded(int(selected_kit_pad_)+change,0,15)));accum_[index]-=change*1000;return true;}if(index<=4){uint16_t id=uint16_t(320+selected_kit_pad_*4+index-1);float current=parameter_base(project_,track_const(selected_),id);auto step=track_const(selected_).kit.steps[selected_kit_pad_][selected_step_];unsigned field=index-1;if(shifted() && step.fx_lock[field]!=255)current=field?float(step.fx_lock[field])/127:float(step.fx_lock[field]);const auto* d=target_descriptor(id);float value=field?clamp_parameter(id,current+change*d->step):float(next_insert_type(unsigned(current),change));if(shifted()){step.fx_lock[field]=uint8_t(field?lroundf(value*127):unsigned(value));ok=set_kit_step(selected_kit_pad_,selected_step_,step);}else ok=set_parameter(id,value);if(ok)accum_[index]-=change*1000;return ok;}else{unsigned field=index==5?3:index==6?4:0;uint16_t id=kit_mix_parameter_id(selected_kit_pad_,field);ok=set_parameter(id,clamp_parameter(id,track_parameter(track_const(selected_),id)+change*0.02f));}if(ok)accum_[index]-=change*1000;return ok;}
   if((fx_page_ && fx_page_!=3 && index>=7) || (fx_page_==3 && !*knob_label(index))){accum_[index]-=change*1000;return false;}uint16_t id=fx_page_==3?uint16_t(94+index):fx_page_?uint16_t((fx_page_==2?87:70)+index):index<6?uint16_t(64+index):index==6?10:5;const auto* d=target_descriptor(id);float current=parameter_base(project_,track_const(selected_),id);if(shifted())for(const auto& lock:track_const(selected_).steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id)){current=lock.value;break;}float v=fx_page_==3 && index%4==0?float(next_insert_type(unsigned(current),change)):clamp_parameter(id,current+change*d->step);ok=lock_path()?set_lock(selected_step_,id,v):set_parameter(id,v);
  } else if(index==0) {
   int next=bounded(int(project_.tempo)+change,20,300);Command after{CommandType::SetTempo,0,0,uint16_t(next)},before=after;before.value=project_.tempo;ok=edit(after,before);
  } else if(index==1) {
   if(!(controls_[0]&0x40) && engine_model_parameter(track(selected_).instrument)<0){accum_[index]-=change*1000;return false;}
   if(controls_[0]&0x40){int old=track(selected_).steps[selected_step_].sound;int next=(old==kNoPreset?-1:old)+change;if(next<0)next=kNoPreset;else if(next>=int(kPresetSlots))next=int(kPresetSlots)-1;ok=set_sound_lock(selected_step_,unsigned(next));if(ok)accum_[index]-=change*1000;return ok;}
   int local=engine_model_parameter(track(selected_).instrument);if(local<0){accum_[index]-=change*1000;return false;}ParameterTarget target=engine_target(track(selected_).instrument,unsigned(local));float next=clamp_target(target,editing_parameter(target)+change);ok=lock_path()?set_lock(selected_step_,target,next):set_parameter(target,next);
  } else if(index<=6) {
   unsigned p=index-2;if(p>=instrument_descriptor(unsigned(track(selected_).instrument))->macro_controls){accum_[index]-=change*1000;return false;} const auto& d=engine_parameter(track(selected_).instrument,p)->value;float next=fmaxf(d.minimum,fminf(d.maximum,editing_parameter(uint16_t(32+p))+change*d.step));
   if(lock_path()) ok=set_lock(selected_step_,uint16_t(32+p),next);
   else ok=set_parameter(uint16_t(32+p),next);
  } else {
   bool length=controls_[0]&0x40; int old=length?track(selected_).length:track(selected_).root_note,next=old+change,max=length?int(kSteps):127,min=length?1:0; if(next<min)next=min; if(next>max)next=max;
   Command after{length?CommandType::SetLength:CommandType::SetNote,selected_,0,uint16_t(next)},before=after; before.value=uint16_t(old); ok=edit(after,before);
  }
  if(ok) { accum_[index]-=change*1000; dirty_=true; } return ok;
 }
auto Performance::macro_value(unsigned index,float value,bool active) -> bool{if(index>=8 || !(value>=0 && value<=1))return false;Command after{CommandType::SetMacroValue,0,uint8_t(index),uint16_t(active)},before=after;after.scalar=value;before.scalar=project_.macros[index].value;before.value=project_.macros[index].active;return edit(after,before);}
auto Performance::macro_route(unsigned index,unsigned slot,MacroRoute route) -> bool{route.parameter=bind_parameter_target(track_const(selected_).instrument,route.parameter);if(index>=8 || slot>=kMacroRoutes || (route.enabled && !macro_target_allowed(route.parameter)) || !route.tracks || unsigned(route.curve)>unsigned(MacroCurve::Smooth) || unsigned(route.source)>unsigned(ModSource::Velocity) || !valid_target_layer(route.parameter,route.mode,route.low) || !valid_target_layer(route.parameter,route.mode,route.high))return false;Command after{CommandType::SetMacroRoute,0,uint8_t(index),uint16_t(slot)},before=after;after.route=route;before.route=project_.macros[index].routes[slot];return edit(after,before);}
auto Performance::erase_parameter_data(uint16_t id) -> bool{id=bind_parameter_target(track_const(selected_).instrument,id);auto* after=new PatternState(project_,project_.active_pattern);auto& t=after->tracks[selected_];bool changed=false;for(auto& s:t.steps)for(auto& lock:s.locks)if(lock.enabled && lock.id==lock_target(selected_step_,id)){lock.enabled=false;changed=true;}for(auto& lane:t.automation)if(lane.enabled && lane.parameter==id){lane.enabled=false;changed=true;}if(!changed){delete after;return false;}return commit_pattern(after);}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::knob_parameter(unsigned i)const -> uint16_t{if(scene_panel() && !modal_active())return 0;if(composition_modal_ || (mode_==UiMode::Generate && gen_page_==5) || (mode_==UiMode::Clip && !clip_follow_page_ && shifted() && i==7))return 0;if(twin_modal_)return 0;if(mode_==UiMode::Library)return 0;if(browser_editing())return 0;if(input_values())return 0;if(mode_==UiMode::Mixer && audio_lane().kind!=TrackKind::Instrument && i<2)return 0;if(synth_core_page())return core_parameter(i);if(layer_page())return 0;if(auto target=held_model_target(i))return target;if(audio_page())return 0;if(i==1 && !shifted() && (mode_==UiMode::Synth || mode_==UiMode::Pad || mode_==UiMode::Keyboard || mode_==UiMode::Chord || step_hold_edit()) && !source_select_ && !wave_profile() && instrument_view_==0){int local=engine_model_parameter(track_const(selected_).instrument);if(local>=0 && track_const(selected_).instrument==Instrument::PlaitsMacro)return engine_target(track_const(selected_).instrument,unsigned(local));}if(native_synth_page())return core_parameter(i);if(mode_==UiMode::Clip && clip_follow_page_)return 0;if(i>=8 || repeat_mode_)return 0;if(mode_==UiMode::Song)return 0;if(source_select_ && mode_==UiMode::Synth)return i==5?1:i==6?2:0;if(mode_==UiMode::Perform && performance_page_==4 && i<7)return 0;if(track_const(selected_).instrument==Instrument::DrumKit && (mode_==UiMode::Pad || kit_edit_page()) && i>=2 && i<=6)return kit_mix_parameter_id(selected_kit_pad_,i-2);if(track_const(selected_).instrument==Instrument::DrumKit && (mode_==UiMode::Pad || mode_==UiMode::Step || mode_==UiMode::Sampler))return 0;if(mode_==UiMode::Synth && instrument_view_==3 && (unsigned(track_const(selected_).instrument)>=unsigned(Instrument::WaveSequence) && unsigned(track_const(selected_).instrument)<=unsigned(Instrument::SpectralFreeze))){const auto* d=engine_page_descriptor(unsigned(track_const(selected_).instrument));return i==7 && !shifted() && d && d->lab_tail==LabTail::Fold?32:0;}if(mode_==UiMode::Perform && !performance_page_ && shifted()){if(control_all_ && i==0)return 0;}if(synth_parameter(i))return synth_parameter(i);if(core_parameter(i))return core_parameter(i);if(mode_==UiMode::Synth && !wave_profile() && instrument_view_==2)return 0;if(mode_==UiMode::Effects && fx_page_==4)return i>=1 && i<=4?uint16_t(320+selected_kit_pad_*4+i-1):0;if(mode_==UiMode::Effects && fx_page_==5)return i==4?chain_key_parameter():0;if(mode_==UiMode::Effects && fx_page_==3)return uint16_t(94+i);if(mode_==UiMode::Effects)return fx_page_?(i<7?uint16_t((fx_page_==2?87:70)+i):0):i<6?uint16_t(64+i):i==6?10:5;if(mode_==UiMode::Mixer || (mode_==UiMode::Perform && (performance_page_==0 || performance_page_==2)))return channel_parameter(i);if(mode_==UiMode::Modulation){if(!modulation_page_){uint16_t ids[8];for(unsigned n=0;n<8;++n)ids[n]=modulation_parameter_id(n,track_const(selected_).lfo_sync>=.5f);return ids[i];}if(modulation_page_==3 && i==2)return uint16_t(128+midi_cc_cursor_);if(modulation_page_==4 && (i==3 || i==4))return uint16_t(256+nrpn_slot_);return 0;}if(mode_==UiMode::Sampler){if(sampler_page_>=3)return 0;if(sampler_page_==1){static const uint16_t ids[]={81,82,80,83,84,85,86,0};return ids[i];}if(sampler_page_==2)return 0;static const uint16_t ids[]={0,0,0,0,0,1,3,4};return ids[i];}if(((mode_==UiMode::Synth || mode_==UiMode::Pad || mode_==UiMode::Keyboard || mode_==UiMode::Chord) || step_hold_edit()) && i>=2 && i<=6 && !wave_profile() && i-2<instrument_descriptor(unsigned(track_const(selected_).instrument))->macro_controls)return uint16_t(32+i-2);return 0;}
auto Performance::knob_origin(unsigned i)const -> ControlOrigin{
 if(i>=8 || lock_path() || !visual_fresh())return {};
 const uint16_t id=knob_parameter(i);
 if(id>=64 && id<=76)return visual_.effects_origin[id-64];
 if(!id || visual_.controls_target[i]!=((uint32_t(selected_)<<16)|id) ||
    visual_.expression_pattern[selected_]!=project_.active_pattern)return {};
 return visual_.controls_origin[i];
}
auto Performance::knob_display_value(unsigned i)const -> float{uint16_t id=knob_parameter(i);if(id>=64 && id<=76 && !lock_path() && visual_fresh())return visual_.effects[id-64];if(id && !lock_path() && visual_fresh() && visual_.expression_pattern[selected_]==project_.active_pattern && visual_.controls_target[i]==((uint32_t(selected_)<<16)|id))return visual_.controls_value[i];return knob_value(i);}
auto Performance::knob_display_normalized(unsigned i)const -> float{uint16_t id=knob_parameter(i);const auto* d=id?target_descriptor(id):nullptr;return d && d->maximum>d->minimum?ui::clamp01((knob_display_value(i)-d->minimum)/(d->maximum-d->minimum)):knob_normalized(i);}
auto Performance::effective_parameter(uint16_t id)const -> float{if(engine_target(id)){if(target_engine(id)!=track_const(selected_).instrument)return parameter_base(project_,track_const(selected_),id);const auto* d=engine_parameter(target_engine(id),target_local(id));if(d && visual_.sample && visual_.pattern[selected_]==project_.active_pattern){if(d->target==EngineValueTarget::Macro)return visual_.parameters[selected_][d->offset];if(d->target==EngineValueTarget::Sample)return visual_.sample_values[selected_][d->offset];}return parameter_base(project_,track_const(selected_),id);}if(visual_.sample && visual_.expression_pattern[selected_]==project_.active_pattern){if(id==260)return visual_.pitch_bend[selected_];if(id==261)return visual_.expression_pressure[selected_];}if(id>=64 && id<=76 && visual_.sample)return visual_.effects[id-64];if(visual_.sample && visual_.pattern[selected_]==project_.active_pattern){if(id>=94 && id<=101)return visual_.track_insert[selected_][id-94];if(id>=87 && id<=93)return visual_.track_compressor[selected_][id-87];if(id>=80 && id<=86)return visual_.sample_values[selected_][id-80];if(id==9)return visual_.pressure_depth[selected_];if(id==10)return visual_.reverb_send[selected_];if(id>=1 && id<=8)return visual_.track_parameters[selected_][id-1];if(id>=32 && id<=36)return visual_.parameters[selected_][id-32];}return parameter_base(project_,track_const(selected_),id);}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto Performance::extra_knob(unsigned index,int change,bool& handled) -> bool{
 if(scene_panel() && !modal_active()){
  handled=true;
  if(index==0)scene_slot_=uint8_t(bounded(int(scene_slot_)+change,0,15));
  if(index==1)scene_bars_=uint8_t(bounded(int(scene_bars_)+change,1,16));
  dirty_=true;return true;
 }
 if(mode_==UiMode::Mixer && audio_lane().kind!=TrackKind::Instrument && index<2){handled=true;auto a=audio_lane();if(index)a.pan=fmaxf(-1,fminf(1,a.pan+change*0.02f));else a.gain=fmaxf(0,fminf(2,a.gain+change*0.02f));return set_audio_lane(selected_,a);}
 if(audio_page()){handled=true;return audio_knob(index,change);}
  if(mode_==UiMode::Clip && !clip_follow_page_ && shifted() && index==7){handled=true;copy_track_only_=change>0;dirty_=true;return true;}
  if(mode_==UiMode::Clip && clip_follow_page_){handled=true;if(index==4){int next=bounded(int(knob_value(4))+change,0,int(kPresetSlots));return set_sound_override(next?unsigned(next-1):65535);}auto f=track_const(selected_).clip_follow;return edit_clip_follow_control(f,clip_follow_knob_control(index),change) && set_clip_follow(f);}
if(mode_==UiMode::Song){
 handled=true;const auto d=song_knob_control(index,song_controls());if(!d.enabled)return false;
 int value=d.adjusted(int(knob_value(index)),change,shifted());
 switch(d.action){
  case SongAction::Section:song_cursor_=uint8_t(value-1);dirty_=true;return true;
  case SongAction::Move:return reorder_song_section(unsigned(value-1),false);
  case SongAction::Track:return select_track(unsigned(value-1));
  case SongAction::Loop:
  case SongAction::Enable:{
   bool enable=d.action==SongAction::Enable, old=enable?project_.song.enabled:project_.song.loop;
   if(old==(change>0))return true;
   Command after{CommandType::SetSongFlag,0,uint8_t(enable),uint16_t(change>0)},before=after;
   before.value=old;return edit(after,before);
  }
  default:break;
 }
 auto sec=project_.song.sections[song_cursor_];
 switch(d.action){
  case SongAction::Scene:sec.scene=uint8_t(value-1);break;
  case SongAction::Bars:sec.bars=uint16_t(value);break;
  case SongAction::Repeats:{unsigned bars=song_scene_bars(project_,sec.scene);unsigned reps=unsigned(d.adjusted(int((sec.bars+bars-1)/bars),change));sec.bars=uint16_t(reps*bars);break;}
  case SongAction::Transpose:sec.transpose=int8_t(value);break;
  case SongAction::Ticks:sec.ticks=uint32_t(value);break;
  case SongAction::Pattern:sec.patterns[selected_]=uint8_t(value-1);sec.restart_mask|=uint16_t(1u<<selected_);break;
  default:return false;
 }
 return song_section_send(song_cursor_,sec);
}if(mode_==UiMode::Sampler && sampler_page_>=3){handled=true;const auto& t=track_const(selected_);bool kit=t.instrument==Instrument::DrumKit;auto e=kit?t.kit.pads[selected_kit_pad_].edit:t.sample_edit;if(sampler_page_==3){switch(index){case 0:e.start=fmaxf(0.0f,fminf(e.end-0.0001f,e.start+change*0.01f));break;case 1:e.end=fmaxf(e.start+0.0001f,fminf(1.0f,e.end+change*0.01f));break;case 2:e.mode=SampleMode(bounded(int(e.mode)+change,0,4));break;case 3:e.speed=fmaxf(0.0625f,fminf(8.0f,e.speed+change*0.05f));break;case 4:e.start=fmaxf(0.0f,fminf(e.end-0.0001f,e.start+change*0.0002f));break;case 5:e.end=fmaxf(e.start+0.0001f,fminf(1.0f,e.end+change*0.0002f));break;case 6:e.attack_ms=fmaxf(0.0f,fminf(2000.0f,e.attack_ms+change*5));break;case 7:e.release_ms=fmaxf(0.0f,fminf(4000.0f,e.release_ms+change*5));break;}return sample_edit(e);}unsigned count=e.slice_count?e.slice_count:(kit?1:t.sample_slices);if(index==0 || index==4){slice_cursor_=uint8_t(bounded(int(slice_cursor_)+change,0,int(count?count-1:0)));dirty_=true;return true;}if(index==1 || index==2){if(!e.slice_count){e.slice_count=uint8_t(count);for(unsigned i=0;i<=count;++i)e.markers[i]=float(i)/count;for(unsigned i=0;i<16;++i)e.pads[i]%=uint8_t(count);}unsigned at=(slice_cursor_%e.slice_count)+(index==2);if(at && at<e.slice_count){float value=e.markers[at]+change*0.002f;if(value>e.markers[at-1]+0.0001f && value<e.markers[at+1]-0.0001f)e.markers[at]=value;}return sample_edit(e);}if(index==3){e.choke=uint8_t(bounded(int(e.choke)+change,0,16));return sample_edit(e);}if(!e.zone_count && e.slice_count){e.zone_count=e.slice_count;for(unsigned i=0;i<e.zone_count;++i){auto& z=e.zones[i];z.key_low=uint8_t(i*128/e.zone_count);z.key_high=uint8_t((i+1)*128/e.zone_count-1);z.velocity_low=1;z.velocity_high=127;z.root=uint8_t(bounded(int(t.root_note)+int(i),0,127));}}if(slice_cursor_>=e.zone_count)return false;auto z=e.zones[slice_cursor_];if(index==7)z.root=uint8_t(bounded(int(z.root)+change,0,127));else if(index==5 && zone_vel_)z.velocity_low=uint8_t(bounded(int(z.velocity_low)+change,1,int(z.velocity_high)));else if(index==6 && zone_vel_)z.velocity_high=uint8_t(bounded(int(z.velocity_high)+change,int(z.velocity_low),127));else if(index==5)z.key_low=uint8_t(bounded(int(z.key_low)+change,0,int(z.key_high)));else if(index==6)z.key_high=uint8_t(bounded(int(z.key_high)+change,int(z.key_low),127));else return false;e.zones[slice_cursor_]=z;return sample_edit(e);}if(repeat_mode_){handled=true;unsigned dir=project_.ui.arp_direction,oct=project_.ui.arp_octaves,gate=project_.ui.repeat_gate;if(index==0 && repeat_mode_==2)dir=unsigned(bounded(int(dir)+change,0,3));else if(index==1 && repeat_mode_==2)oct=unsigned(bounded(int(oct)+change,1,4));else if(index==2)gate=unsigned(bounded(int(gate)+change*5,10,100));else if(index==3)return set_repeat_latch(change>0);else return false;return repeat_config(dir,oct,gate);}if(mode_==UiMode::Diagnostics){handled=true;return index==0?encoder(change):false;}
  if(mode_==UiMode::Browser || mode_==UiMode::Routing){handled=true;auto r=project_.routing;if(mode_==UiMode::Browser){if(index==0)return move_browser(change);if(index==1)return select_track(unsigned(bounded(int(selected_)+change,0,15)));if(midi_browser()){if(index==2){Command after{CommandType::SetMidiChannel,selected_,0,uint16_t(bounded(int(track_const(selected_).midi_channel)+change,0,15))},before=after;before.value=track_const(selected_).midi_channel;return edit(after,before);}if(index==3)return false;}unsigned slot=selected_sample_slot();if(index==7){bool next=change>0;if(next==browser_.favorites_only)return true;bool previous=browser_.favorites_only;browser_.favorites_only=next;if(request_file(FileAction::Refresh)){dirty_=true;return true;}browser_.favorites_only=previous;return false;}if((index==2 || index==3) && (slot>=kSampleAssets || !project_.assets[slot].path[0]))return false;if(index==2 || index==3){auto m=project_.assets[slot].metadata;if(index==2)m.root=uint8_t(bounded(int(m.root)+change,0,127));if(index==3)m.bpm=uint16_t(bounded(int(m.bpm)+change,0,300));return asset_playback(slot,m.root,m.bpm);}if(index==4)r.main=ui::clamp01(r.main+change*0.02f);if(index==5)r.cue=ui::clamp01(r.cue+change*0.02f);if(index==6)r.preview=ui::clamp01(r.preview+change*0.02f);}else{if(routing_fx_page_ && group_send_page_){if(index==0){group_cursor_=uint8_t(bounded(int(group_cursor_)+change,0,7));dirty_=true;return true;}auto& group=r.groups[group_cursor_];if(index==1 || index==2 || index==7){uint16_t id=index==7?group_parallel_id(group_cursor_):group_send_id(group_cursor_,index-1);float value=clamp_parameter(id,knob_value(index)+change*0.02f);return lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);}if(index==3)group.gain=ui::clamp01(group.gain+change*0.02f);else if(index==4)group.output=uint8_t(bounded(int(group.output)+change,0,3));else if(index==5){uint16_t mask=uint16_t(1u<<selected_);for(auto& other:r.groups)other.members&=uint16_t(~mask);if(change>0)group.members|=mask;}else if(index==6)return select_track(unsigned(bounded(int(selected_)+change,0,15)));Command after{CommandType::SetRouting,0,0,0},before=after;after.routing=r;before.routing=project_.routing;return edit(after,before);}if(routing_fx_page_){if(index==0){group_cursor_=uint8_t(bounded(int(group_cursor_)+change,0,7));dirty_=true;return true;}auto& group=r.groups[group_cursor_];if(index>=1 && index<=4){uint16_t id=group_fx_id(group_cursor_,group_fx_slot_*4+index-1);const auto* d=target_descriptor(id);float value=index==1?float(next_insert_type(unsigned(knob_value(index)),change)):clamp_parameter(id,knob_value(index)+change*d->step);return lock_path()?set_lock(selected_step_,id,value):set_parameter(id,value);}if(index==5)group.gain=ui::clamp01(group.gain+change*0.02f);else if(index==6)group.output=uint8_t(bounded(int(group.output)+change,0,3));else if(index==7){uint16_t mask=uint16_t(1u<<selected_);for(auto& other:r.groups)other.members&=uint16_t(~mask);if(change>0)group.members|=mask;}Command after{CommandType::SetRouting,0,0,0},before=after;after.routing=r;before.routing=project_.routing;return edit(after,before);}if(shifted() && index<4){if(index==0){group_cursor_=uint8_t(bounded(int(group_cursor_)+change,0,7));dirty_=true;return true;}auto& group=r.groups[group_cursor_];if(index==1)group.gain=ui::clamp01(group.gain+change*0.02f);else if(index==2)group.output=uint8_t(bounded(int(group.output)+change,0,3));else{uint16_t mask=uint16_t(1u<<selected_);for(auto& other:r.groups)other.members&=uint16_t(~mask);if(change>0)group.members|=mask;}Command after{CommandType::SetRouting,0,0,0},before=after;after.routing=r;before.routing=project_.routing;return edit(after,before);}if(index<4){float* values[]={&r.main,&r.cue,&r.preview,&r.monitor};*values[index]=ui::clamp01(*values[index]+change*0.02f);}if(index==4){Command after{CommandType::SetTrackBus,selected_,0,uint16_t(bounded(int(track_const(selected_).output_bus)+change,0,3))},before=after;before.value=track_const(selected_).output_bus;return edit(after,before);}if(index==5)r.monitor_bus=uint8_t(bounded(int(r.monitor_bus)+change,0,3));if(index==6)return false;if(index==7)return select_track(unsigned(bounded(int(selected_)+change,0,15)));}Command after{CommandType::SetRouting,0,0,0},before=after;after.routing=r;before.routing=project_.routing;return edit(after,before);}
  if(mode_==UiMode::Sampler && sampler_page_){handled=true;auto e=track_const(selected_).sample_edit;const auto& t=track_const(selected_);if(sampler_page_==1){static const uint16_t ids[]={81,82,80,83,84,85,86};if(index<7){auto* d=target_descriptor(ids[index]);float v=clamp_parameter(ids[index],editing_parameter(ids[index])+change*d->step);return lock_path()?set_lock(selected_step_,ids[index],v):set_parameter(ids[index],v);}e.mode=SampleMode(bounded(int(e.mode)+change,0,4));return sample_edit(e);}if(index==0 && shifted())return set_step_sample_lock(selected_step_,301,bounded(int(step_sample_lock_value(selected_step_,301))+change,-1,int((e.slice_count?e.slice_count:t.sample_slices)-1)));if(index==7 && shifted())return set_step_sample_lock(selected_step_,302,bounded(int(step_sample_lock_value(selected_step_,302))+change,-1,1));if(index==0)return set_sample_region(unsigned(bounded(int(t.sample_slice)+change,0,int((e.slice_count?e.slice_count:t.sample_slices)-1))),e.slice_count?e.slice_count:t.sample_slices,t.sample_loop,t.sample_reverse);if(index==4)e.choke=uint8_t(bounded(int(e.choke)+change,0,16));if(index==5){sample_pad_=uint8_t(bounded(int(sample_pad_)+change,0,15));return true;}if(index==6)e.pads[sample_pad_]=uint8_t(bounded(int(e.pads[sample_pad_])+change,0,int((e.slice_count?e.slice_count:t.sample_slices)-1)));if(index==7)return set_sample_region(t.sample_slice,t.sample_slices,t.sample_loop,change>0);if(index==3){unsigned count=unsigned(bounded(int(e.slice_count?e.slice_count:t.sample_slices)+change,1,64));e.zone_count=0;e.slice_count=uint8_t(count);for(unsigned i=0;i<=count;++i)e.markers[i]=float(i)/count;for(unsigned i=0;i<16;++i)e.pads[i]%=uint8_t(count);}if(index==1 || index==2){if(!e.slice_count){e.slice_count=t.sample_slices;for(unsigned i=0;i<=e.slice_count;++i)e.markers[i]=float(i)/e.slice_count;}unsigned at=(t.sample_slice%e.slice_count)+(index==2);if(at && at<e.slice_count){float value=e.markers[at]+change*0.002f;float lo=e.markers[at-1]+0.00001f,hi=e.markers[at+1]-0.00001f;e.markers[at]=value<lo?lo:value>hi?hi:value;}}return sample_edit(e);}



  if(mode_==UiMode::Synth && instrument_view_==3 && (unsigned(track_const(selected_).instrument)>=unsigned(Instrument::WaveSequence) && unsigned(track_const(selected_).instrument)<=unsigned(Instrument::SpectralFreeze))){handled=true;auto c=track_const(selected_).creative;const auto& t=track_const(selected_);if(index==0){creative_lane_=uint8_t(bounded(int(creative_lane_)+change,0,5));return true;}if(index==1){creative_cell_=uint8_t(bounded(int(creative_cell_)+change,0,7));return true;}if(index==6 && shifted()){tuning_note_=uint8_t(bounded(int(tuning_note_)+change,0,11));return true;}if(index==2)c.value[creative_lane_][creative_cell_]=uint8_t(bounded(int(c.value[creative_lane_][creative_cell_])+change,0,127));else if(index==3)c.length[creative_lane_]=uint8_t(bounded(int(c.length[creative_lane_])+change,1,8));else if(index==4)c.mutation=uint8_t(bounded(int(c.mutation)+change,0,100));else if(index==5)c.follower_source=uint8_t(bounded(int(c.follower_source)+change,0,16));else if(index==6)c.follower_amount=int8_t(bounded(int(c.follower_amount)+change,-100,100));else if(index==7){const auto* d=engine_page_descriptor(unsigned(t.instrument));LabTail lt=d?d->lab_tail:LabTail::None;if(shifted()){Command after{CommandType::SetTuning,0,tuning_note_,0},before=after;before.scalar=project_.tuning[tuning_note_];after.scalar=float(bounded(int(before.scalar)+change,-100,100));return edit(after,before);}if(lt==LabTail::Fold)return set_parameter(32,clamp_parameter(32,track_parameter(t,32)+change*0.02f));Command after{CommandType::SetSampleSlot,selected_,0,uint16_t(bounded(int(t.sample_slot)+change,0,63))},before=after;before.value=t.sample_slot;return edit(after,before);}return creative(c);}

  handled=true;const auto& t=track_const(selected_);bool shift=shifted();
  if(mode_==UiMode::Synth && !synth_core_page() && !wave_profile() && instrument_view_==0 && shift && index==0){sound_slot_=uint8_t(bounded(int(sound_slot_)+change,0,int(kPresetSlots)-1));return true;}
  if(mode_==UiMode::Scene && index>=5){if(index==5){scene_slot_=uint8_t(bounded(int(scene_slot_)+change,0,15));return true;}auto chain=project_.chain;auto& f=chain.follow[scene_slot_];if(index==6){if(shift)f.weight=uint8_t(bounded(int(f.weight)+change,0,100));else f.bars=uint8_t(bounded(int(f.bars)+change,0,16));}else if(shift)f.condition=FollowCondition(bounded(int(f.condition)+change,0,2));else{int value=f.probability==255?-1:int(f.probability);value=bounded(value+change,-1,100);f.probability=value<0?255:uint8_t(value);}return set_chain(chain);}
  if(mode_==UiMode::Perform && performance_page_==3){if(index!=0)return false;return mutation_set(t.mutation.seed,unsigned(bounded(int(t.mutation.amount)+change,0,100)),false);}
  if(mode_==UiMode::Perform && performance_page_==1)return macro_value(index,ui::clamp01(project_.macros[index].value+change*0.02f));
  if(mode_==UiMode::Step){
   if((step_hold_edit() && index>=2 && index<=6) || held_model_target(index)){handled=false;return false;}
   if(step_attribute_knob(index)){const auto& s=t.steps[selected_step_];unsigned bits=unsigned(s.slide())|(unsigned(s.accent())<<1),mask=index==2?2u:1u;Command after{CommandType::SetStepAttributes,selected_,selected_step_,uint16_t(change>0?bits|mask:bits&~mask)},before=after;before.value=uint16_t(bits);return edit(after,before);}
   if(index==0){handled=false;return false;}if(index==1 && !shift)return set_step_note(selected_step_,unsigned(bounded(int(t.steps[selected_step_].note)+change,0,127)));
   if(index==1 && shift && t.instrument==Instrument::Sampler)return set_step_sample_lock(selected_step_,300,bounded(int(step_sample_lock_value(selected_step_,300))+change,-1,63));
   if(index==1 && shift)return set_sound_lock(selected_step_,unsigned(bounded((t.steps[selected_step_].sound==kNoPreset?-1:int(t.steps[selected_step_].sound))+change,-1,int(kPresetSlots)-1))==unsigned(-1)?kNoPreset:unsigned(bounded((t.steps[selected_step_].sound==kNoPreset?-1:int(t.steps[selected_step_].sound))+change,-1,int(kPresetSlots)-1)));
   Command after{CommandType::SetVelocity,selected_,selected_step_,0},before=after;int value=0;const auto& step=t.steps[selected_step_];
   if(index==2){value=bounded(int(step.velocity)+change*4,1,127);before.value=step.velocity;}
   else if(index==3){after.type=before.type=CommandType::SetGate;value=bounded(int(step.gate)+change*6,1,384);before.value=step.gate;}
   else if(index==4){after.type=before.type=CommandType::SetProbability;value=bounded(int(step.probability)+change*5,0,100);before.value=step.probability;}
   else if(index==5){after.type=before.type=CommandType::SetRatchet;value=bounded(int(step.ratchet)+change,1,8);before.value=step.ratchet;}
   else if(index==6 && shift){after.type=before.type=CommandType::SetSwing;value=bounded(int(project_.patterns[project_.active_pattern].swing)+change*2,0,100);before.value=project_.patterns[project_.active_pattern].swing;}
   else if(index==6){after.type=before.type=CommandType::SetMicrotiming;after.scalar=float(snap_center(int(step.microtiming),bounded(int(step.microtiming)+change*4,-192,192)));before.scalar=step.microtiming;return edit(after,before);}
   else {after.type=before.type=CommandType::SetLength;value=bounded(int(t.length)+change,1,int(kSteps));before.value=t.length;}after.value=uint16_t(value);return edit(after,before);
  }
  if(mode_==UiMode::Modulation && modulation_page_==1){
   if(index==0){automation_lane_=uint8_t(bounded(int(automation_lane_)+change,0,1));return true;}if(index==2){automation_cell_=uint8_t(bounded(int(automation_cell_)+change,0,int(kAutomationSteps)-1));return true;}if(index>6)return false;
   auto lane=t.automation[automation_lane_];if(unavailable_target(lane.parameter) && (index==3 || index==5))return false;
   if(index==1){lane.parameter=next_target(t.instrument,lane.parameter,change);for(float& v:lane.values)v=lane.mode==LayerMode::Multiply?1:lane.mode==LayerMode::Add?0:parameter_base(project_,t,lane.parameter);}
   else if(index==3){const auto* d=target_descriptor(lane.parameter);float delta=lane.mode==LayerMode::Multiply?0.02f:d->interpolation==Interpolation::Discrete?1:(d->maximum-d->minimum)/50;float v=lane.values[automation_cell_]+change*delta;float lo=lane.mode==LayerMode::Add?-(d->maximum-d->minimum):lane.mode==LayerMode::Multiply?0:d->minimum,hi=lane.mode==LayerMode::Add?d->maximum-d->minimum:lane.mode==LayerMode::Multiply?2:d->maximum;lane.values[automation_cell_]=v<lo?lo:v>hi?hi:v;}
   else if(index==4)lane.length=uint16_t(bounded(int(lane.length)+change,1,int(kAutomationSteps)));
   else if(index==5){lane.mode=LayerMode(bounded(int(lane.mode)+change,0,2));for(float& v:lane.values)v=lane.mode==LayerMode::Multiply?1:lane.mode==LayerMode::Add?0:parameter_base(project_,t,lane.parameter);}
   else if(index==6)lane.enabled=change>0;
   return automation(automation_lane_,lane);
  }
  if(mode_==UiMode::Modulation && modulation_page_==2){
   if(index==0){macro_index_=uint8_t(bounded(int(macro_index_)+change,0,7));return true;}if(index==1){macro_route_=uint8_t(bounded(int(macro_route_)+change,0,int(kMacroRoutes)-1));return true;}auto route=project_.macros[macro_index_].routes[macro_route_];if(unavailable_target(route.parameter) && (index==3 || index==4 || (index==5 && !shifted()) || (index==7 && shifted())))return false;
   if(index==2 && shifted())route.source=ModSource(bounded(int(unsigned(route.source))+change,0,int(unsigned(ModSource::Velocity))));
   else if(index==2){route.parameter=next_macro_target(t.instrument,route.parameter,change);const auto* d=target_descriptor(route.parameter);route.low=route.mode==LayerMode::Multiply?1:route.mode==LayerMode::Add?0:d->minimum;route.high=route.mode==LayerMode::Multiply?2:route.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;}
   else if(index==3 || index==4){const auto* d=target_descriptor(route.parameter);float& v=index==3?route.low:route.high;float delta=route.mode==LayerMode::Multiply?0.02f:d->interpolation==Interpolation::Discrete?1:(d->maximum-d->minimum)/50;v+=change*delta;float lo=route.mode==LayerMode::Add?-(d->maximum-d->minimum):route.mode==LayerMode::Multiply?0:d->minimum,hi=route.mode==LayerMode::Multiply?2:route.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;v=v<lo?lo:v>hi?hi:v;}
   else if(index==5 && shifted())route.curve=MacroCurve(bounded(int(route.curve)+change,0,int(MacroCurve::Smooth)));
   else if(index==5){route.mode=LayerMode(bounded(int(route.mode)+change,0,2));const auto* d=target_descriptor(route.parameter);route.low=route.mode==LayerMode::Multiply?1:route.mode==LayerMode::Add?0:d->minimum;route.high=route.mode==LayerMode::Multiply?2:route.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;}
   else if(index==6 && shifted()){uint16_t bit=uint16_t(1u<<selected_);uint16_t mask=change>0?uint16_t(route.tracks|bit):uint16_t(route.tracks&~bit);if(!mask)return false;route.tracks=mask;}else if(index==6)route.tracks=change>0?0xffff:uint16_t(1u<<selected_);else if(shifted()){if((change>0)!=(route.low>route.high)){float value=route.low;route.low=route.high;route.high=value;}}else route.enabled=change>0;
   return macro_route(macro_index_,macro_route_,route);
  }
  if(mode_==UiMode::Modulation && modulation_page_==4){if(index==0){nrpn_slot_=uint8_t(bounded(int(nrpn_slot_)+change,0,3));return true;}const auto& n=t.nrpn[nrpn_slot_];if(index==1 || index==2 || index==5){Command after{CommandType::SetNrpnConfig,selected_,nrpn_slot_,uint16_t(index==1?change>0:n.enabled)},before=after;before.value=n.enabled;before.parameter=n.number;before.scalar=float(n.registered);after.scalar=index==5?float(change>0):float(n.registered);after.parameter=uint16_t(index==2?bounded(int(n.number)+change*(shift?128:1),0,16383):n.number);if(after.value && after.scalar==1 && after.parameter==16383)return false;return edit(after,before);}if(index==3 || index==4){uint16_t id=uint16_t(256+nrpn_slot_);bool edit_lock=shift || index==4;int current=n.value;if(edit_lock)for(const auto& lock:t.steps[selected_step_].locks)if(lock.enabled && lock.id==lock_target(selected_step_,id)){current=int(lock.value);break;}float value=float(bounded(current+change*(index==3 && shift?128:1),0,16383));return edit_lock?set_lock(selected_step_,id,value):set_parameter(id,value);}return false;}
  if(mode_==UiMode::Modulation && modulation_page_==3){
   if(shift && index==0){midi_input_cursor_=uint8_t(bounded(int(midi_input_cursor_)+change,0,15));return true;}
   if(shift && index==1){if(multitimbral())return false;unsigned old=project_.midi_input_route[midi_input_cursor_];int shown=old==16?0:int(old)+1;int next=bounded(shown+change,0,16);Command after{CommandType::SetMidiInputRoute,0,midi_input_cursor_,uint16_t(next?next-1:16)},before=after;before.value=old;return edit(after,before);}
   if(index==3 && shift){int shown=t.midi_program==128?0:int(t.midi_program)+1;int next=bounded(shown+change,0,128);Command after{CommandType::SetMidiProgram,selected_,0,uint16_t(next?next-1:128)},before=after;before.value=t.midi_program;return edit(after,before);}
   if(index==7 && shift)return seek_song(unsigned(bounded(int(song_position_)+change,0,16383)));
   if(index==0){Command after{CommandType::SetMidiChannel,selected_,0,uint16_t(bounded(int(t.midi_channel)+change,0,15))},before=after;before.value=t.midi_channel;return edit(after,before);}
   if(index==1){midi_cc_cursor_=uint8_t(bounded(int(midi_cc_cursor_)+change,0,127));return true;}
   if(index==2){uint16_t id=uint16_t(128+midi_cc_cursor_);float value=clamp_parameter(id,editing_parameter(id)+change);return shift?set_lock(selected_step_,id,value):set_parameter(id,value);}
   if(index==3){Command after{CommandType::SetTranspose,selected_,0,0},before=after;after.scalar=float(bounded(int(t.transpose)+change,-48,48));before.scalar=t.transpose;return edit(after,before);}
   if(index==4){Command after{CommandType::SetVelocityScale,selected_,0,0},before=after;after.scalar=t.velocity_scale+change*0.02f;after.scalar=after.scalar<0?0:after.scalar>2?2:after.scalar;before.scalar=t.velocity_scale;return edit(after,before);}
   if(index==5){Command after{CommandType::SetScale,selected_,uint8_t(bounded(int(t.scale_root)+change,0,11)),t.scale_mask},before=after;before.step=t.scale_root;return edit(after,before);}
   if(index==6){unsigned current=scale_index(t.scale_mask);unsigned next=current==kScalePresets?(change>0?0:kScalePresets-1):unsigned(bounded(int(current)+change,0,int(kScalePresets)-1));Command after{CommandType::SetScale,selected_,t.scale_root,scale_presets()[next].mask},before=after;before.value=t.scale_mask;return edit(after,before);}
   Command after{CommandType::SetExternalClock,0,0,uint16_t(change>0)},before=after;before.value=project_.midi_clock_slave;return edit(after,before);
  }
  handled=false;return false;
 }
}
