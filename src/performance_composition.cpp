#include "performance.h"
#include "composition_operations.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("Os")
#endif
namespace groove {
auto Performance::composition_notice(const char* message,bool error) -> bool{copy_text(composition_message_,sizeof composition_message_,message);notify(error?UiNotice::CompositionFailed:UiNotice::CompositionChanged);dirty_=true;return !error;}
auto Performance::paste_pattern() -> bool{
 if(!pattern_copied_)return composition_notice("COPY A PHRASE OR PATTERN FIRST",true);
 if(clipboard_track_only_){if(!phrase_clipboard_)return false;return commit_composition_phrase(clipboard_track_,*phrase_clipboard_);}
 auto* after=alloc_new<PatternState>(*pattern_clipboard_);if(!after)return memory_refused();return commit_pattern(after);
}
auto Performance::commit_composition_phrase(unsigned track_index,const PhraseState& phrase) -> bool{
 if(track_index>=kTracks || !allocation_admitted(sizeof(TrackHistory),2))return memory_refused();
 auto* before=alloc_new<TrackHistory>(track_at(project_,project_.active_pattern,track_index));auto* after=before?alloc_new<TrackHistory>(*before):nullptr;if(!after){delete before;return memory_refused();}
 before->phrase_only=after->phrase_only=true;copy_phrase_fields(*after,phrase);
 unsigned pattern=project_.active_pattern;if(!engine_.replace_track_phrase(pattern,track_index,*after)){delete before;delete after;return composition_notice("PHRASE EDIT BUSY / ORIGINAL KEPT",true);}
 Command c{CommandType::ApplyPattern,uint8_t(track_index),1,uint16_t(pattern)};c.parameter=uint16_t(1u<<track_index);push_history(c,c,nullptr,nullptr,before,after);install_track_phrase(track_views_.at(pattern,track_index),*after);clear_record_ids(pattern,c.parameter);refresh_steps();return true;
}
unsigned Performance::unused_pattern(unsigned source)const{
 uint16_t used=uint16_t(1u<<source);
 for(const auto& clip:project_.clips)used|=uint16_t(1u<<clip.pattern);
 for(const auto& scene:project_.scenes)for(auto pattern:scene.pattern_for_track)used|=uint16_t(1u<<pattern);
 for(unsigned i=0;i<project_.song.length;++i){
  const auto& section=project_.song.sections[i];
  if(section.ticks)for(auto pattern:section.patterns)used|=uint16_t(1u<<pattern);
 }
 for(auto pattern:pending_)if(pattern>=0)used|=uint16_t(1u<<pattern);
 for(unsigned offset=1;offset<kPatterns;++offset){
  const unsigned slot=(source+offset)%kPatterns;
  if(!(used&(1u<<slot)) && pattern_is_empty(slot))return slot;
 }
 return kPatterns;
}
bool Performance::make_section_unique(){
 if(scene_take_requested_ || song_cursor_>=project_.song.length)return false;
 auto section=project_.song.sections[song_cursor_];
 auto scene=project_.scenes[section.scene];
 const unsigned source=section.ticks?section.patterns[selected_]:scene.pattern_for_track[selected_];
 const unsigned target=unused_pattern(source);
 if(target==kPatterns)return composition_notice("NO UNREFERENCED PATTERN",true);
 unsigned scene_slot=0;
 if(!section.ticks){
  while(scene_slot<kScenes && !scene_empty(scene_slot))++scene_slot;
  if(scene_slot==kScenes)return composition_notice("NO UNREFERENCED SCENE",true);
 }
 if(engine_.command_space()<3)return composition_notice("SECTION EDIT BUSY",true);
 if(!allocation_admitted(sizeof(PatternState),2))return memory_refused();
 auto* before=alloc_new<PatternState>(project_,target);
 auto* after=before?alloc_new<PatternState>(project_,source):nullptr;
 if(!after){delete before;return memory_refused();}
 before->include_settings=after->include_settings=false;
 if(!engine_.replace_pattern(target,*after,0xffff,true)){delete before;delete after;return composition_notice("PATTERN BUSY",true);}
 EditGroup group(*this);
 Command pattern{CommandType::ApplyPattern,0,1,uint16_t(target)};
 push_history(pattern,pattern,before,after);install_pattern(project_,target,*after);
 if(section.ticks)section.patterns[selected_]=uint8_t(target);
 else{
  Command next{CommandType::SetScene,0,0,uint16_t(scene_slot)},old=next;
  scene.pattern_for_track[selected_]=uint8_t(target);
  next.scene=scene;old.scene=project_.scenes[scene_slot];
  if(!edit(next,old))return group.finish(false);
  section.scene=uint8_t(scene_slot);
 }
 if(!group.finish(song_section_send(song_cursor_,section)))return false;
 select_pattern(target);set_mode(UiMode::Step);
 return composition_notice("EDIT THIS SECTION / PAGE BACK TO SONG");
}
auto Performance::duplicate_variation() -> bool{
 if(!variation_valid(variation_))return composition_notice("SELECT THIN / +/-1-12 ST / DROP TRACK",true);
 unsigned from=project_.active_pattern,target=unused_pattern(from);
 if(target>=kPatterns)return composition_notice("NO UNUSED EMPTY PATTERN / SOURCE KEPT",true);
 if(!allocation_admitted(sizeof(PatternState),2))return memory_refused();
 auto* before=alloc_new<PatternState>(project_,target);auto* after=before?alloc_new<PatternState>():nullptr;if(!after){delete before;return memory_refused();}
 vary_pattern(*after,project_,from,variation_);
 if(variation_.kind==PatternVariation::DropTrack){auto* empty=alloc_new<PhraseState>();if(!empty){delete before;delete after;return memory_refused();}copy_phrase_fields(after->tracks[variation_.drop_track],*empty);delete empty;}
 if(!engine_.replace_pattern(target,*after,0xffff,true)){delete before;delete after;return composition_notice("PATTERN EDIT BUSY / SOURCE KEPT",true);}
 Command c{CommandType::ApplyPattern,0,1,uint16_t(target)};push_history(c,c,before,after);install_pattern(project_,target,*after);select_pattern(target);return composition_notice("VARIATION COPIED / SOURCE KEPT");
}
auto Performance::begin_block() -> bool{
 if(modal_active() || file_action_pending())return false;
 uint16_t fields[]={uint16_t(selected_+1),1,1,16,uint16_t(project_.active_pattern+1),uint16_t(selected_+1),1,0};
 __builtin_memcpy(block_fields_,fields,sizeof fields);composition_modal_=3;dirty_=true;return true;
}
auto Performance::apply_block() -> bool{
 const unsigned from=block_fields_[0]-1,tracks=block_fields_[1],first=block_fields_[2]-1,count=block_fields_[3];
 const auto action=BlockAction(block_fields_[7]);
 const bool clear=action==BlockAction::Clear;
 const unsigned pattern=project_.active_pattern,target=clear?pattern:block_fields_[4]-1;
 const unsigned to=clear?from:block_fields_[5]-1,start=clear?first:block_fields_[6]-1;
 if(from+tracks>kTracks || to+tracks>kTracks || first+count>kSteps || start+count>kSteps)
  return composition_notice("BLOCK OUTSIDE TRACK OR STEP RANGE",true);
 for(unsigned n=0;n<tracks;++n){
  const auto source=track_at(project_,pattern,from+n),dest=track_at(project_,target,to+n);
  if(project_.audio[from+n].kind!=TrackKind::Instrument || project_.audio[to+n].kind!=TrackKind::Instrument ||
     (source.instrument==Instrument::DrumKit)!=(dest.instrument==Instrument::DrumKit) || dest.frozen_asset!=255 ||
     (action==BlockAction::Move && source.frozen_asset!=255) || first+count>source.length)return composition_notice("CHECK LENGTH / KIT / AUDIO / FROZEN TRACK",true);
 }
 if(action==BlockAction::Move && pattern==target && from==to && first==start)
  return composition_notice("BLOCK ALREADY AT DESTINATION");
 auto* edit=alloc_new<BlockEdit>(action,BlockOrigin{pattern,from,first},BlockOrigin{target,to,start},tracks,count);
 if(!edit)return memory_refused();
 if(!edit->capture(project_)){edit->release();return memory_refused();}
 if(!install_block(*edit,true)){edit->release();return composition_notice("BLOCK EDIT BUSY / ORIGINAL KEPT",true);}
 Command cmd{CommandType::ApplyBlockEdit,0,0,0};push_history(cmd,cmd);
 history_[history_cursor_-1].block=edit;
 return composition_notice(clear?"BLOCK CLEARED / ONE UNDO":action==BlockAction::Move?"BLOCK MOVED / ONE UNDO":"BLOCK COPIED / ONE UNDO");
}
bool Performance::install_block(BlockEdit& edit,bool forward){
 if(!engine_.submit_block_edit(edit,forward))return false;
 edit.apply(project_,forward);
 edit.changed_ranges([&](unsigned pattern,uint16_t mask){clear_record_ids(pattern,mask);});
 refresh_steps();return true;
}
auto Performance::begin_variation() -> bool{if(modal_active() || file_action_pending())return false;composition_modal_=1;dirty_=true;return true;}
auto Performance::composition_apply() -> bool{if(!composition_modal_)return false;bool ok=composition_modal_==3?apply_block():composition_modal_==1?duplicate_variation():duplicate_scene(composition_scene_source_,composition_scene_target_);if(ok)composition_modal_=0;return ok;}
auto Performance::composition_knob(unsigned index,int delta) -> bool{int change=delta/1000;if(!change && delta)change=delta>0?1:-1;if(!change)return false;
 if(composition_modal_==3){
  if(index>=8)return false;
  block_fields_[index]=uint16_t(block_knob(index).adjusted(block_fields_[index],change));dirty_=true;return true;
 }
 if(composition_modal_==2){if(index!=0)return false;composition_scene_target_=uint8_t(bounded(int(composition_scene_target_)+change,0,15));dirty_=true;return true;}
 if(index==0)variation_.kind=PatternVariation(bounded(int(variation_.kind)+change,0,2));else if(index==1){if(variation_.kind==PatternVariation::Thin)variation_.density=uint8_t(bounded(int(variation_.density)+change,0,100));else if(variation_.kind==PatternVariation::Transpose){int value=bounded(int(variation_.transpose)+change,-12,12);if(!value)value=change>0?1:-1;variation_.transpose=int8_t(value);}else variation_.drop_track=uint8_t(bounded(int(variation_.drop_track)+change,0,15));}else return false;dirty_=true;return true;
}
auto Performance::harmony_generate() -> bool{
 unsigned target=selected_;if(harmony_source_==target)return composition_notice("HARMONY: CHOOSE DIFFERENT SOURCE / TARGET",true);
 if(project_.audio[harmony_source_].kind!=TrackKind::Instrument || project_.audio[target].kind!=TrackKind::Instrument || project_.tracks[harmony_source_].instrument==Instrument::DrumKit || project_.tracks[target].instrument==Instrument::DrumKit)return composition_notice("HARMONY NEEDS TWO MELODIC TRACKS",true);
 auto* next=alloc_new<TrackState>(track_const(target));if(!next)return memory_refused();bool ok=make_harmony(*next,track_const(harmony_source_),track_const(target),harmony_mode_);
 if(!ok){delete next;return composition_notice("SOURCE HAS NO CHORD STEPS / CHECK TARGET RANGE",true);}auto* phrase=alloc_new<PhraseState>();if(!phrase){delete next;return memory_refused();}copy_phrase_fields(*phrase,*next);delete next;ok=commit_composition_phrase(target,*phrase);delete phrase;if(ok)composition_notice("HARMONY WRITTEN / ONE UNDO");return ok;
}
auto Performance::commit_composition_pattern(PatternState* after) -> bool{
 auto* before=alloc_new<PatternState>(project_,project_.active_pattern);if(!before){delete after;return memory_refused();}
 before->include_settings=after->include_settings;before->groove_only=after->groove_only;
 if(!engine_.replace_pattern(project_.active_pattern,*after,0xffff,true)){delete before;delete after;return composition_notice("PATTERN EDIT BUSY / ORIGINAL KEPT",true);}
 Command c{CommandType::ApplyPattern,0,1,project_.active_pattern};push_history(c,c,before,after);install_pattern(project_,project_.active_pattern,*after);refresh_steps();return true;
}
bool Performance::export_groove(GrooveTemplate& out)const{
 if(!groove_copied_)return false;
 for(unsigned i=0;i<16;++i){out.timing[i]=groove_clip_timing_[i];out.velocity[i]=groove_clipboard_.velocity[i];}
 return true;
}
void Performance::import_groove(const GrooveTemplate& input){
 groove_clipboard_=GrooveState{};groove_clipboard_.preset=4;groove_clipboard_.amount=100;
 for(unsigned i=0;i<16;++i){groove_clip_timing_[i]=input.timing[i];groove_clipboard_.velocity[i]=input.velocity[i];}
 groove_copied_=true;groove_clip_clipped_=false;set_mode(UiMode::Generate);gen_page_=2;dirty_=true;
}
auto Performance::apply_groove_all() -> bool{
 if(!allocation_admitted(sizeof(PatternState),2))return memory_refused();
 auto* after=alloc_new<PatternState>(project_,project_.active_pattern);if(!after)return memory_refused();
 after->groove_only=true;
 GrooveState groove=groove_copied_?groove_clipboard_:track_const(selected_).groove;bool limited=groove_copied_ && paste_groove(groove_clip_timing_,project_.patterns[project_.active_pattern].swing,groove);for(auto& track:after->tracks)track.groove=groove;
 bool ok=commit_composition_pattern(after);if(ok)composition_notice(limited?"GROOVE APPLIED ALL / TIMING LIMITED":"GROOVE APPLIED TO ALL 16 TRACKS");return ok;
}

auto Performance::reorder_song_section(unsigned destination,bool copy) -> bool{
 auto next=project_.song;const unsigned source=song_cursor_;
 if(scene_take_requested_ || source>=next.length)return false;
 const auto section=next.sections[source];
 if(copy){
  if(next.length>=32 || destination>next.length)return false;
  for(unsigned i=next.length;i>destination;--i)next.sections[i]=next.sections[i-1];
  ++next.length;
 }else{
  if(destination>=next.length)return false;
  if(source==destination)return true;
  for(unsigned i=source;i<destination;++i)next.sections[i]=next.sections[i+1];
  for(unsigned i=source;i>destination;--i)next.sections[i]=next.sections[i-1];
 }
 next.sections[destination]=section;
 if(!song_send(next))return false;
 song_cursor_=uint8_t(destination);return true;
}
auto Performance::song_skeleton() -> bool{
 if(project_.song.length)return composition_notice("SONG HAS SECTIONS / SKELETON NEEDS EMPTY SONG",true);
 if(scene_take_requested_)return composition_notice("END ARRANGEMENT TAKE FIRST",true);
 SongState next=project_.song;next.length=5;next.enabled=next.loop=true;const unsigned bars[]={4,8,8,8,4};for(unsigned i=0;i<5;++i){next.sections[i]=SongSection{};next.sections[i].scene=uint8_t(i);next.sections[i].bars=uint16_t(bars[i]);}
 if(!song_send(next))return composition_notice("SONG EDIT BUSY / ORIGINAL KEPT",true);
 song_cursor_=0;return composition_notice("SKELETON: 4 / 8 / 8 / 8 / 4 BARS");
}
auto Performance::scene_empty(unsigned slot)const -> bool{
 if(slot>=kScenes || project_.scene_banks[slot].mask || slot==project_.active_scene || int(slot)==queued_scene_)return false;
 const auto& s=project_.scenes[slot];if(s.mute_mask)return false;for(auto pattern:s.pattern_for_track)if(pattern)return false;
 for(unsigned i=0;i<project_.chain.length;++i)if(project_.chain.scenes[i]==slot)return false;
 for(unsigned i=0;i<project_.song.length;++i)if(!project_.song.sections[i].ticks && project_.song.sections[i].scene==slot)return false;
 return true;
}
auto Performance::begin_scene_duplicate() -> bool{
 if(modal_active() || file_action_pending())return false;
 composition_scene_source_=scene_slot_;unsigned target=kScenes;for(unsigned i=1;i<kScenes;++i){unsigned slot=(scene_slot_+i)%kScenes;if(scene_empty(slot)){target=slot;break;}}
 if(target==kScenes)return composition_notice("NO EMPTY UNREFERENCED SCENE",true);
 composition_scene_target_=uint8_t(target);composition_modal_=2;dirty_=true;return true;
}
auto Performance::duplicate_scene(unsigned source,unsigned target) -> bool{
 if(source>=kScenes || source==target || !scene_empty(target))return composition_notice("DEST SCENE OCCUPIED / LIVE OR REFERENCED",true);
 if(engine_.command_space()<kTracks+2)return composition_notice("SCENE BUSY",true);
 EditGroup group(*this);
 Command after{CommandType::SetScene,0,0,uint16_t(target)},before=after;after.scene=project_.scenes[source];before.scene=project_.scenes[target];if(!edit(after,before))return composition_notice("SCENE EDIT BUSY / ORIGINAL KEPT",true);
 const auto& bank=project_.scene_banks[source];
 for(unsigned t=0;t<kTracks;++t)if(bank.mask&(1u<<t)){
  Command assign{CommandType::SetScene,uint8_t(t),1,uint16_t(target)},clear=assign;
  assign.parameter=1;assign.scene_tone=bank.tones[t];
  if(!edit(assign,clear))return group.finish(false);
 }
 group.finish(true);
 scene_slot_=uint8_t(target);return composition_notice("SCENE COPIED / NOT LAUNCHED / ONE UNDO");
}
}
