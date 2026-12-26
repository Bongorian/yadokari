// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "layer_controls.h"
namespace groove {
auto UiRenderer::selection_signature(const Performance& perf, ConstTrackView t, unsigned pattern) const  -> uint64_t{
  uint64_t h=1469598103934665603ull;
  h=fnv(h,perf.selected_track()); h=fnv(h,perf.selected_kit_pad()); h=fnv(h,pattern); h=fnv(h,unsigned(t.instrument));
  h=fnv(h,perf.selected_step()); h=fnv(h,unsigned(perf.shifted())); h=fnv(h,unsigned(perf.control_all()));
  h=fnv(h,perf.note_repeat_mode()); h=fnv(h,perf.visual().generation);
  return h;
 }
auto UiRenderer::start_transition(uint64_t now,int direction) -> void{
  for(unsigned side=0;side<2;++side)for(int y=0;y<ui::Layout::body_h;++y)for(unsigned x=0;x<480;++x)body_snapshot_[side][y*480+x]=pixels[side][(ui::Layout::body_y+y)*480+x];
  transition_.begin(now,direction);transition_pending_=true;
 }
auto UiRenderer::composite_transition(uint64_t now) -> void{
  if(transition_pending_){unsigned mask=0;for(unsigned side=0;side<2;++side){bool changed=false;for(int y=0;y<ui::Layout::body_h && !changed;++y)for(unsigned x=0;x<480;++x)if(body_snapshot_[side][y*480+x]!=pixels[side][(ui::Layout::body_y+y)*480+x]){changed=true;break;}if(changed)mask|=1u<<side;}transition_.changed_sides(mask);transition_pending_=false;}
  int shift=transition_.offset(now);if(!shift)return;
  for(unsigned side=0;side<2;++side)if(transition_.sides()&(1u<<side))for(int y=0;y<ui::Layout::body_h;++y){auto* row=&pixels[side][(ui::Layout::body_y+y)*480];for(int x=0;x<480;++x)body_scratch_[x]=row[x];for(int x=0;x<480;++x){int src=x-shift;row[x]=src>=0 && src<480?body_scratch_[src]:body_snapshot_[side][y*480+x];}}
 }
auto UiRenderer::knobs_active(const Performance& perf,uint64_t now) const  -> bool{
  for(unsigned i=0;i<8;++i){
   if(!(perf.knob_overlay_mask()&(1u<<i)))continue;
   if(perf.knob_value(i)!=previous_[i] || perf.knob_origin(i).key()!=previous_origin_[i] ||
      perf.knob_display_value(i)!=previous_live_[i])return true;
   if(smooth_[i]!=perf.knob_normalized(i)) return true;

  }
  return false;
 }
auto UiRenderer::draw(const ProjectState& p,const Performance& perf,unsigned peak,unsigned load,WavView sample) -> void{
  (void)peak;(void)load;theme=ui::Theme::by_index(perf.visual_settings().theme);brightness(perf.device_settings().screen);uint64_t now=perf.ui_time();if(last_mode_!=int(perf.mode()))page_ms_=now;
  if(perf.transfer_view().active){const auto& v=perf.transfer_view();layout_reset();clip_y();transition_.cancel();text_clock(now,false);for(unsigned side=0;side<2;++side)fill(side,0,0,480,272,theme.background);
   for(unsigned side=0;side<2;++side)relief(side,13,71,454,142,theme.surface);
   soft_keys(perf);label_band(0,24,30,430,28,"FILE TRANSFER",theme.text,Font::Heading);label_band(1,24,30,280,28,v.usb?"USB-C / FILES":v.wired?"ETHERNET / FILES":"WI-FI / FILES",theme.text,Font::Heading);label_band(1,321,30,92,28,page_family_name(UiMode::Settings),theme.secondary,Font::Small);
   label_band(0,24,78,430,22,v.usb || v.wired?"TRANSPORT":"SSID",theme.secondary,Font::Small);label_band(0,24,100,430,34,v.ssid,theme.text,Font::Heading);
   label_band(0,24,151,430,22,v.usb?"HOST TOOL":"CONNECTION CODE",theme.secondary,Font::Small);label_band(0,24,174,430,40,v.usb?"tools/files/usb_files.py":v.code,theme.accent,v.usb?Font::Body:Font::Number);
   label_band(1,24,78,430,22,v.usb?"SESSION":"ADDRESS",theme.secondary,Font::Small);label_band(1,24,100,430,30,v.usb?"PHYSICAL CABLE / NO CODE":v.address,theme.text,Font::Heading);label_band(1,24,130,430,18,v.discovery,theme.secondary,Font::Small);label_band(1,24,155,430,24,v.status,theme.secondary,Font::Small);label_band(0,24,224,430,20,"PERFORMANCE PAUSED / CLOSE TO RESUME",theme.warn,Font::Small);
   fill(1,24,188,430,4,theme.surface);if(v.length)fill(1,24,188,int(430.0*double(v.received)/double(v.length)),4,theme.accent);char remaining[24];format_value(remaining,float(v.remaining),0);label_band(1,24,222,220,24,v.usb?"IDLE TIMEOUT":"CLOSES IN",theme.secondary,Font::Small);label_band(1,252,222,202,24,remaining,theme.text,Font::Heading);
   initialized_=false;return;
  }
  if(meter_generation_!=perf.visual().generation || now<last_ms_){for(auto& m:meters_)m=ui::MeterBallistics{};meter_generation_=perf.visual().generation;}
  for(unsigned t=0;t<16;++t)meters_[t].update(perf.visual_fresh()?perf.visual().peak[t]:0,now,now>=last_ms_?now-last_ms_:0);
  const auto t=track_at(p,p.active_pattern,perf.selected_track());
  const bool chimera_performance=t.instrument==Instrument::Chimera &&
       (perf.mode()==UiMode::Pad || perf.mode()==UiMode::Chord ||
        (perf.mode()==UiMode::Step && !perf.tracker_view()) ||
        (perf.mode()==UiMode::Keyboard && !perf.step_chord_editor()));
  if(perf.mode()==UiMode::Sampler || perf.mode()==UiMode::Browser || (t.instrument==Instrument::Sampler && (perf.mode()==UiMode::Synth || perf.mode()==UiMode::Pad || perf.mode()==UiMode::Step))){
   WavView source=perf.mode()==UiMode::Browser?perf.browser().preview:sample;
   if(wave_cache_.update(source,perf.browser(),perf.visual().generation) || wave_cache_.pending())body_invalidated_=true;
  }
  uint64_t context=unsigned(perf.mode());const unsigned contexts[]={unsigned(perf.tracker_view()),unsigned(perf.step_overview()),unsigned(perf.follow_display()),perf.selected_track(),perf.selected_kit_pad(),p.active_pattern,unsigned(t.instrument),perf.instrument_view(),unsigned(perf.synth_monitor()),perf.generate_page(),unsigned(perf.wave_profile()),unsigned(perf.wave_clock()),unsigned(perf.control_all()),perf.selected_step(),perf.generate_lane(),unsigned(perf.shifted()),unsigned(perf.select_held()),perf.modulation_page(),perf.performance_page(),perf.sampler_page(),perf.slice_cursor(),unsigned(perf.zone_vel()),perf.fx_page(),perf.settings_page(),perf.settings_cursor(),perf.group_cursor(),perf.fx_focus_slot(),perf.chain_node(),perf.song_cursor(),unsigned(perf.source_select()),perf.source_cursor(),unsigned(perf.source_arm_unknown()),unsigned(perf.routing_fx_page()),unsigned(perf.group_send_page()),perf.group_fx_slot(),perf.note_repeat_mode(),unsigned(perf.clip_follow_page()),unsigned(t.clip_follow.action),t.clip_follow.cycles,t.clip_follow.target,t.clip_follow.probability,unsigned(perf.scene_take_requested()),perf.visual().generation};for(unsigned key:contexts)context=(context^key)*1099511628211ull;if(perf.mode()==UiMode::Song){auto key=[&](uint32_t v){context=(context^v)*1099511628211ull;};key(p.song.length);key(p.song.enabled);key(p.song.loop);for(unsigned i=0;i<p.song.length;++i){const auto& sec=p.song.sections[i];key(sec.scene);key(sec.bars);key(sec.ticks);key(sec.mute_mask);key(sec.playing_mask);key(sec.restart_mask);key(uint8_t(sec.transpose));for(auto pattern:sec.patterns)key(pattern);}}
  if(perf.on_perform_page(PerformLiveFx)){
   const unsigned indicators[]={perf.performance_fx_quantize(),unsigned(perf.performance_fx_tail()),
    unsigned(perf.playing()),perf.visual().performance_fx_next,perf.visual().performance_fx_grid,
    unsigned(perf.visual().performance_fx_progress*400),perf.performance_fx_bank(),unsigned(perf.performance_fx_mode()),unsigned(perf.performance_fx_latched()),unsigned(perf.fill_active()),unsigned(perf.fx_active()),perf.visual().performance_fx_pending,perf.visual().performance_fx_actual_mode,perf.visual().performance_fx_mode,unsigned(perf.morph_position()*1000),unsigned(perf.visual_fresh())};
   for(unsigned v:indicators)context=(context^v)*1099511628211ull;
  }
  if(perf.mode()==UiMode::Settings){auto key=[&](uint64_t value){context=(context^value)*1099511628211ull;};key(perf.device_saved());
   if(perf.settings_page()==3){
    key(perf.test_pad());key(perf.test_strike());key(perf.test_pressure());
    key(perf.device_settings().velocity);key(perf.velocity_fixed());
   }
   if(perf.settings_page()==4)key(perf.visual().sample);
   if(perf.settings_page()==5)for(const char* c=perf.network_midi_status();*c;++c)key(uint8_t(*c));
   if(perf.settings_page()==6){key(perf.storage_valid());key(perf.storage_free());key(perf.storage_total());}}
  for(unsigned n=0;n<16;++n)context=(context^unsigned(ui::track_engine_kind(p,n)))*1099511628211ull;
  for(const char* name=t.track_name;*name;++name)context=(context^uint8_t(*name))*1099511628211ull;
  for(const char* name=t.preset_name;*name;++name)context=(context^uint8_t(*name))*1099511628211ull;
  if(perf.mode()==UiMode::Project){for(const char* n=perf.project_path();*n;++n)context=(context^uint8_t(*n))*1099511628211ull;context=(context^perf.asset_cursor())*1099511628211ull;context=(context^perf.midi_capture_state())*1099511628211ull;for(const char* n=perf.midi_capture_path();*n;++n)context=(context^uint8_t(*n))*1099511628211ull;for(const auto& asset:p.assets)for(const char* n=asset.path;*n;++n)context=(context^uint8_t(*n))*1099511628211ull;}
  if(perf.mode()==UiMode::Browser || perf.mode()==UiMode::Library || perf.source_select() || perf.browser_editing()){const auto& b=perf.browser();auto key=[&](unsigned v){context=(context^v)*1099511628211ull;};auto text_key=[&](const char* text){for(;*text;++text)key(uint8_t(*text));key(0);};key(b.library_list);key(b.processing);key(unsigned(perf.pending_file_action()));key(b.library_offset);key(b.library_total);key(b.folder_offset);key(b.folder_total);key(b.library_kits);key(b.library_originals);key(b.edit.duplicate);key(b.cursor);key(b.count);key(unsigned(b.edit.operation));key(b.edit.cursor);key(b.edit.include_fx);key(b.previewing);text_key(b.directory);text_key(b.status);text_key(b.edit.name);for(unsigned i=0;i<b.count;++i){text_key(b.entries[i].name);key(b.entries[i].directory);key(unsigned(b.library_engine[i]));key(b.library_factory[i]);key(b.library_revision[i]);}}
  if(perf.recording_page() || perf.mode()==UiMode::Sampler || (perf.mode()==UiMode::Routing && !perf.routing_fx_page())){const auto target=perf.recording_target();const auto take=perf.resample_view();const unsigned state[]={target.track,target.pattern,target.kit_pad,perf.recording_source(),unsigned(perf.recording_origin()),unsigned(perf.recording_controls().stopping),unsigned(perf.recording_quantized()),unsigned(perf.pending_file_action()),unsigned(perf.recording_file_busy()),unsigned(perf.resampling()),unsigned(perf.resample_cancel_pending()),take.source,take.bars,take.target.track,take.target.pattern,take.target.kit_pad,unsigned(perf.audio_available()),unsigned(perf.scene_take_requested())};for(unsigned v:state)context=(context^v)*1099511628211ull;}
  if(perf.mode()==UiMode::Sampler || perf.mode()==UiMode::Browser){const auto& b=perf.browser();context=(context^uintptr_t(b.analysis_source))*1099511628211ull;context=(context^uintptr_t(sample.reader?static_cast<const void*>(sample.reader):static_cast<const void*>(sample.data)))*1099511628211ull;context=(context^sample.frames)*1099511628211ull;context=(context^unsigned(b.analysis_pending))*1099511628211ull;}
  if(perf.help_visible())context=fnv(context,perf.page_map()?perf.page_cursor()+1:0);
  if(perf.mode()==UiMode::Scene){
   context=fnv(context,perf.scene_panel()|(perf.scene_auto()<<1)|(perf.scene_bars()<<2));
   context=fnv(context,perf.scene_mask());context=fnv(context,p.scene_banks[perf.scene_slot()].mask);
   context=fnv(context,perf.visual().blend_scene|(perf.visual().blend_running<<5));
   context=fnv(context,unsigned(perf.visual().blend_amount*432));
  }
  if(perf.mode()==UiMode::Mixer)context=fnv(context,perf.mixer_view());
  unsigned touches=0;
  for(unsigned i=0;i<8;++i)if(perf.knob_touched(i))touches|=1u<<i;
  context=fnv(context,touches);
  context_matches_=context==last_context_;text_clock(now,!context_matches_);
  const char* toast_text=perf.notice()!=UiNotice::None?perf.notice_text():perf.file_notice_text();
  KnobValue warning;
  const auto voice=perf.visual().voice_notice;
  const bool show_voice=!*toast_text && voice.issue!=VoiceIssue::None;
  if(show_voice){
   warning.append("TRACK");warning.number(voice.track+1,0);
   switch(voice.issue){
    case VoiceIssue::WaveTrack:warning.append("WAVE LIMIT / LOWER UNISON");break;
    case VoiceIssue::WaveTotal:warning.append("WAVE LIMIT / FREEZE A TRACK");break;
    case VoiceIssue::Talk:warning.append("CHECK TALK FX AND UNISON");break;
    case VoiceIssue::Model:warning.append("TRY ANOTHER VOICE MODEL");break;
    case VoiceIssue::Asset:warning.append("RELOAD SOUND ASSET");break;
    case VoiceIssue::Layer:warning.append("CHECK LAYER PARTS AND COST");break;
    case VoiceIssue::Native:warning.append("DSP FULL / FREEZE A TRACK");break;
    case VoiceIssue::NativeChange:warning.append("DSP FULL / KEPT PRIOR SOUND");break;
    case VoiceIssue::Voices:warning.append("VOICE LIMIT / RELEASE KEYS");break;
    case VoiceIssue::None:break;
   }
   toast_text=warning.text;
  }
  uint32_t toast_hash=2166136261u;for(const char* ch=toast_text;*ch;++ch)toast_hash=(toast_hash^uint8_t(*ch))*16777619u;
  bool toast_active=*toast_text!=0,toast_changed=toast_active!=toast_was_ || toast_hash!=toast_hash_;
  // Partial redraw (SPEC 2.5 / 9-4, Stage 1 prerequisite): the canvas
  // is persistent, so a band whose inputs did not change keeps its
  // pixels and its draw calls are skipped. The header band (soft
  // keys, titles, meters, popups at y<76) always repaints. The body
  // band repaints on a context change (mode, subpages, selection,
  // project generation), while the transport plays or recording runs
  // (playheads / visualizer / waveform), while a dialog is or was on
  // screen, while meters or live peaks still carry energy, on a
  // theme change, or on explicit invalidate_body(). The knob band
  // repaints while any knob value, easing, physical knob touch
  // is live. The section 2.5 transition engine will plug its band
  // invalidations into invalidate_body().
  ui::LedFrame pad_output;perf.led_frame(pad_output);bool pad_changed=false;
  for(unsigned i=0;i<16;++i){pad_changed|=last_pad_output_[i]!=pad_output.pads[i];last_pad_output_[i]=pad_output.pads[i];}
  const bool pad_body=perf.mode()==UiMode::Pad || perf.mode()==UiMode::Keyboard || perf.mode()==UiMode::Step || perf.mode()==UiMode::Clip || perf.mode()==UiMode::Scene || (perf.mode()==UiMode::Synth && t.instrument==Instrument::DrumKit) || (perf.mode()==UiMode::Settings && perf.settings_page()==2);
  bool theme_changed=!theme_seen_ || theme.background!=last_theme_bg_ || last_brightness_!=perf.device_settings().screen;last_brightness_=perf.device_settings().screen; theme_seen_=true; last_theme_bg_=theme.background;
  const bool visual_page=perf.mode()==UiMode::Modulation || (perf.mode()==UiMode::Synth && !perf.source_select()) || perf.mode()==UiMode::Sampler || perf.mode()==UiMode::Browser || perf.mode()==UiMode::Library || perf.mode()==UiMode::Mixer || perf.mode()==UiMode::Effects || perf.mode()==UiMode::Perform || (perf.mode()==UiMode::Routing && perf.routing_fx_page());
  uint64_t live_sig=1469598103934665603ull;auto hash_float=[&](float value){uint32_t bits;__builtin_memcpy(&bits,&value,sizeof bits);live_sig=fnv(live_sig,bits);};const auto* measured=perf.analysis();live_sig=fnv(live_sig,measured?1:0);
  if(visual_page)for(unsigned i=0;i<8;++i)hash_float(perf.knob_display_value(i));
  if(perf.synth_monitor()==Performance::SynthMonitor::Scope){
   const auto& f=perf.visual();
   const bool current=perf.visual_fresh() && f.taps.track==perf.selected_track() && f.taps.source==255 && f.taps.generation==f.generation;
   live_sig=fnv(live_sig,current);
   if(current)for(float value:f.taps.pcm[1])hash_float(value);
  }
  if(perf.mode()==UiMode::Synth && t.instrument==Instrument::Wavetable && perf.instrument_view()==kFirstSynthDetailView){
   const unsigned track=perf.selected_track();
   const auto& frame=perf.visual();
   const auto& map=frame.wavetable_map[track];
   live_sig=fnv(live_sig,perf.visual_fresh());live_sig=fnv(live_sig,frame.pattern[track]);
   live_sig=fnv(live_sig,frame.instrument[track]);hash_float(frame.envelope[track]);
   live_sig=fnv(live_sig,map.mode);hash_float(map.warp);hash_float(map.ratio);hash_float(map.pm);hash_float(map.step);hash_float(map.brightness);live_sig=fnv(live_sig,map.spectral);
  }
  if(chimera_performance || (perf.mode()==UiMode::Synth && t.instrument==Instrument::Chimera)){
   const auto& frame=perf.visual();
   live_sig=fnv(live_sig,unsigned(perf.visual_fresh() && frame.taps.track==perf.selected_track()));
   live_sig=fnv(live_sig,unsigned(frame.chimera_available));
   live_sig=fnv(live_sig,frame.chimera.model);
   live_sig=fnv(live_sig,frame.chimera_live);
   live_sig=fnv(live_sig,frame.chimera_mix.talk);
   live_sig=fnv(live_sig,frame.chimera_mix.layer);
   live_sig=fnv(live_sig,frame.chimera_mix.track_slots);
   live_sig=fnv(live_sig,frame.chimera_mix.group_slots);
   live_sig=fnv(live_sig,hardware::pi4_chimera_models());
   if(frame.chimera_live)live_sig=fnv(live_sig,frame.sample);
  }
   if(visual_page && measured)for(unsigned tap=0;tap<3;++tap){for(unsigned i=0;i<kVisualScope;++i){hash_float(measured->scope_low[tap][i]);hash_float(measured->scope_high[tap][i]);}for(unsigned i=0;i<kVisualBands;++i)hash_float(measured->spectrum[tap][i]);}
  unsigned selected=perf.selected_track();hash_float(perf.visual().voice_level[selected]);hash_float(perf.visual().wavetable_phase[selected]);hash_float(perf.visual().wavetable_position[selected]);hash_float(perf.visual().sample_position[selected]);hash_float(perf.visual().morph_position);for(unsigned slot=0;slot<2;++slot)for(unsigned i=0;i<16;++i)hash_float(perf.visual().vocoder_bands[selected][slot][i]);
  hash_float(perf.visual().compressor_reduction);hash_float(perf.visual().track_compressor_reduction[selected]);for(unsigned i=0;i<6;++i)hash_float(perf.visual().node_activity[selected][i]);if(perf.visual().master_peak>.00001f)hash_float(perf.visual().performance_fx_phase);for(unsigned slot=0;slot<2;++slot)for(unsigned i=0;i<16;++i)hash_float(perf.visual().group_vocoder_bands[perf.group_cursor()][slot][i]);
  if(perf.mode()==UiMode::Mixer){
   live_sig=fnv(live_sig,perf.visual_fresh()?perf.visual().native_active:0);
   live_sig=fnv(live_sig,perf.visual_fresh()?perf.visual().native_refused:0);
   for(unsigned t=0;t<kTracks;++t)hash_float(perf.mixer_peak(t));
   if(perf.mixer_master()){
    live_sig=fnv(live_sig,perf.visual_fresh()?perf.visual().sample:0);
    for(unsigned i=0;i<8;++i)live_sig=fnv(live_sig,perf.recent_clip(i));
   }
  }
  if(perf.mode()==UiMode::Synth){
   live_sig=fnv(live_sig,perf.visual_fresh());
   if(t.instrument==Instrument::DaisyAnalogDrums || t.instrument==Instrument::DaisySyntheticDrums){
    live_sig=fnv(live_sig,t.length);
    const unsigned first=perf.page()*16;
    for(unsigned i=first;i<first+16 && i<t.length;++i)live_sig=fnv(live_sig,t.steps[i].enabled?t.steps[i].velocity:0);
   }
  }
  if(perf.mode()==UiMode::Modulation || perf.mode()==UiMode::Effects){
   const auto& v=perf.visual();
   live_sig=fnv(live_sig,perf.visual_fresh());
   if(perf.mode()==UiMode::Effects){
    hash_float(v.delay_input);hash_float(v.compressor_input);hash_float(v.track_compressor_input[selected]);
    live_sig=fnv(live_sig,p.tempo);
    for(float parameter:v.effects)hash_float(parameter);
   }else if(perf.modulation_page()==0){
    hash_float(v.lfo_phase[selected]);hash_float(v.pressure_depth[selected]);
    live_sig=fnv(live_sig,v.expression_pressure[selected]);
    for(float parameter:v.track_parameters[selected])hash_float(parameter);
   }else if(perf.modulation_page()==2){
    const auto& macro=p.macros[perf.macro_index()];
    const auto& route=macro.routes[perf.macro_route()];
    hash_float(macro.value);hash_float(v.macro_value[perf.macro_index()]);
    live_sig=fnv(live_sig,route.tracks);live_sig=fnv(live_sig,unsigned(route.curve));live_sig=fnv(live_sig,unsigned(route.source));
   }
  }
  if(perf.vowel_page() || perf.mode()==UiMode::Effects){
   live_sig=fnv(live_sig,perf.visual().talk_follow&(1u<<selected));
   for(float v:perf.visual().track_insert[selected])hash_float(v);
   if(perf.vowel_page()){
    live_sig=fnv(live_sig,perf.vowel_voice());
    live_sig=fnv(live_sig,perf.vocoder_slot());
    if(perf.vowel_ready())for(unsigned i=0;i<6;++i)hash_float(perf.knob_normalized(i));
   }
  }
  if((visual_page || chimera_performance) && (live_sig!=live_signature_ || visual_motion_[0].active(now) || visual_motion_[1].active(now))){body_invalidated_=true;}live_signature_=live_sig;
  const bool dialog_up=perf.modal_active();
  bool meters=false; for(unsigned m=0;m<16;++m) if(meters_[m].live>0.001f || meters_[m].held>0) meters=true;
  const uint8_t overlay_mask=perf.knob_overlay_mask();const bool overlay=overlay_mask!=0,overlay_changed=overlay_mask!=overlay_mask_was_ || perf.knob_turning_mask()!=turning_mask_was_;
  bool controls_changed=false;for(unsigned i=0;i<8;++i)if(perf.knob_value(i)!=previous_[i])controls_changed=true;
  // Phrase attributes may change without a note/velocity/LED change (Undo,
  // paste, or a SHIFT gesture completed between display frames).
  uint64_t attributes=phrase_signature(p,perf);
  if(perf.mode()==UiMode::Step){
   if(perf.tracker_view())for(unsigned column=0;column<8;++column){unsigned ti=perf.selected_track()/8*8+column;const auto phrase=track_at(p,p.active_pattern,ti);if(p.audio[ti].kind!=TrackKind::Instrument || phrase.instrument==Instrument::DrumKit)continue;bool following=perf.playing() && perf.follow_display() && p.clips[ti].playing && p.clips[ti].pattern==p.active_pattern;unsigned center=following?perf.position(ti):perf.selected_step();for(int row=0;row<ui::Layout::tracker_rows;++row)attributes=fnv(attributes,phrase.steps[tracker_row(center,row-ui::Layout::tracker_rows/2,phrase.length)].attributes);}

  }
  const bool attributes_changed=attributes!=phrase_attributes_;phrase_attributes_=attributes;
  const bool static_body=(perf.mode()==UiMode::Settings && perf.settings_page()!=4 && perf.settings_page()!=6) || perf.mode()==UiMode::Project || (perf.mode()==UiMode::Synth && perf.source_select());
  const bool live_body=!static_body && (perf.playing() || perf.live_recording() || perf.mode()==UiMode::Diagnostics || meters || perf.visual().master_peak>0.001f || perf.visual().input_peak>0.001f);
  repaint_body_=attributes_changed || overlay_changed || scrolling_due(ui::Layout::body_y,ui::Layout::content_end) || (pad_body && pad_changed) || controls_changed || !initialized_ || !context_matches_ || theme_changed || dialog_up || prev_dialog_ || help_was_!=perf.help_visible() || (perf.help_visible() && last_help_page_!=perf.help_page()) || toast_changed || live_body || body_invalidated_;
  body_invalidated_=false;

  repaint_knobs_=overlay && (overlay_changed || repaint_body_ || scrolling_due(ui::Layout::legend_y,ui::Layout::height) || !initialized_ || !context_matches_ || theme_changed || knobs_active(perf,now));
  // View indices are shared by signature and direction; no parallel index lists.
  const unsigned sub[]={perf.instrument_view(),unsigned(perf.synth_monitor()),perf.generate_page(),unsigned(perf.wave_clock()),perf.modulation_page(),perf.performance_page(),perf.sampler_page(),perf.fx_page(),perf.settings_page(),unsigned(perf.source_select()),unsigned(perf.routing_fx_page()),unsigned(perf.group_send_page()),perf.group_fx_slot(),unsigned(perf.step_overview())+2*unsigned(perf.tracker_view())};
  static_assert(sizeof sub / sizeof *sub==subpage_fields);
  uint64_t sub_sig=1469598103934665603ull;for(unsigned v:sub)sub_sig=fnv(sub_sig,v);
  uint64_t sel_sig=selection_signature(perf,t,p.active_pattern);
  if(dialog_up || perf.modal_active() || perf.help_visible() || theme_changed || perf.visual_settings().motion==ui::Motion::Off)transition_.cancel();
  else if(initialized_ && last_mode_>=0){
   if(int(perf.mode())!=last_mode_)start_transition(now,int(perf.mode())>last_mode_?1:-1);
   else if(signatures_valid_ && sub_sig!=last_subpage_sig_ && sel_sig==last_selection_sig_){int dir=1;for(unsigned i=0;i<subpage_fields;++i)if(sub[i]!=last_sub_values_[i]){dir=sub[i]>last_sub_values_[i]?1:-1;break;}start_transition(now,dir);}
  }
  last_subpage_sig_=sub_sig;last_selection_sig_=sel_sig;signatures_valid_=true;for(unsigned i=0;i<subpage_fields;++i)last_sub_values_[i]=sub[i];
  if(transition_.active())repaint_body_=true;
  for(unsigned side=0;side<2;++side){fill(side,0,0,480,64,theme.background);if(repaint_body_){fill(side,0,64,480,ui::Layout::body_h,theme.background);fill(side,4,65,472,1,theme.border);}}
  soft_keys(perf);
  const char* right=perf.mode()==UiMode::Mixer && perf.mixer_master()?"Stereo / RMS dBFS":perf.mode()==UiMode::Mixer && perf.mixer_peaks()?"16 tracks / max dBFS":perf.on_perform_page(PerformTimeline)?"Song audio":perf.audio_page()?"Loop recording":perf.mode()==UiMode::Perform && perf.performance_page()>=PerformTools?perf.page_title():perf.mode()==UiMode::Library?(perf.file_navigation_processing()?"PROCESSING":perf.browser().library_kits?"Kit":"Preset"):perf.mode()==UiMode::Browser?(perf.browser().new_project_list?"Template / empty":perf.file_navigation_processing()?"PROCESSING":perf.midi_browser()?"MIDI import":"Waveform / audition"):perf.mode()==UiMode::Routing?(perf.routing_fx_page()?(perf.group_send_page()?"Group sends":"Group insert"):"Audio buses"):perf.mode()==UiMode::Diagnostics?"Hardware monitor":perf.mode()==UiMode::Mixer?"Channel / routing":perf.mode()==UiMode::Effects?(perf.fx_page()==5?"FX chain":perf.fx_page()==4?"Pad insert":perf.fx_page()==3?"Track inserts":perf.fx_page()==2?"Track compressor":perf.fx_page()==1?"Master compressor":"Delay / Reverb"):perf.mode()==UiMode::Sampler?(perf.sampler_page()==1?"Trim / envelope":perf.sampler_page()==2?(t.instrument==Instrument::DrumKit?"Kit layers":"Slice mapping"):"Sample playback"):perf.mode()==UiMode::Perform?(perf.performance_page()==4?"Live FX":perf.performance_page()==3?"Pattern mutation":perf.performance_page()==2?"Gesture recorder":perf.performance_page()==1?"Performance macros":perf.control_all()?"Control All":"A/B morph"):perf.mode()==UiMode::Song?"Arrangement":perf.mode()==UiMode::Clip?"Clip detail":perf.mode()==UiMode::Scene?(perf.scene_panel()?"Scene morph":"Scene follow"):perf.mode()==UiMode::Settings?"Device settings":perf.mode()==UiMode::Project?"Project assets":perf.mode()==UiMode::Modulation?(perf.modulation_page()==0?"LFO / pressure":perf.modulation_page()==1?"Automation":perf.modulation_page()==2?"Macro routing":perf.modulation_page()==4?"RPN / NRPN":"MIDI routing"):perf.mode()==UiMode::Generate?"Generative tools":track_display_name(t,p.audio[perf.selected_track()].kind);
  header(0,perf.twin_dialog()?"TWIN":perf.composition_dialog()==3?"BLOCK EDIT":perf.composition_dialog()?"DUPLICATE":perf.page_title(),perf,p);header(1,perf.twin_dialog()?"Prepare instrument":perf.composition_dialog()==3?"Destination":perf.composition_dialog()==2?"Scene destination":perf.composition_dialog()?"Pattern variation":right,perf,p);
  layout_band(76,131,ui::Layout::body_y,ui::Layout::content_h);clip_y(ui::Layout::body_y,ui::Layout::content_end);
  if(repaint_body_)page_advice.clear();
  auto performance_visual=[&](){
   if(chimera_performance){chimera_picture(perf);return;}
   if(t.instrument==Instrument::Sampler && (perf.mode()==UiMode::Pad || perf.mode()==UiMode::Step)){sample_picture(t,perf);return;}
   layout_reset();
   if(perf.mode()==UiMode::Pad)clip_rhythm(p,perf);
   else if(perf.mode()==UiMode::Step)note_roll(p,perf);
   else key_map(p,perf);
  };
  if(repaint_body_)switch(perf.mode()){
   case UiMode::Clip:clips(p,perf);break;    case UiMode::Song:song(p,perf);break;
   case UiMode::Scene:scenes(p,perf);break;
   case UiMode::Library:library_catalog(p,perf);break;
   case UiMode::Browser:browser(p,perf);break;
   case UiMode::Routing:routing(p,perf);break;
   case UiMode::Diagnostics:layout_band(64,178,ui::Layout::body_y,ui::Layout::content_h);diagnostics(perf);break;
   case UiMode::Sampler:{unsigned slot=t.instrument==Instrument::DrumKit?t.kit.pads[perf.selected_kit_pad()].sample[0]:t.sample_slot;sampler(t,perf,sample,slot<kSampleAssets?filename(p.assets[slot].path):"No sample");break;}
   case UiMode::Mixer:mixer(p,perf);break;
   case UiMode::Effects:effects(p,perf);break;
   case UiMode::Modulation:modulation_editor(p,perf);break;
   case UiMode::Perform:if(perf.audio_page())audio_lane_page(p,perf);else if(perf.performance_page()>=PerformTools)live_tools_page(p,perf);else if(perf.performance_page()==4)performance_fx_page(perf);else if(perf.performance_page()==3)mutation(p,perf);else if(perf.performance_page()==2)gesture_page(p,perf);else if(perf.performance_page()==1)macro_performance(p);else performance(p,perf);break;
   case UiMode::Generate:generate(p,perf);break;
   case UiMode::Project:project(p,perf);break;
   case UiMode::Settings:settings(perf);break;
   case UiMode::Step:if(perf.tracker_view()){layout_reset();tracker(p,perf);break;}pattern(p,perf);if(t.instrument==Instrument::DrumKit)kit_panel(p,perf);else performance_visual();break;
   case UiMode::Chord:chords(p,perf);performance_visual();break;
   case UiMode::Keyboard:pads(p,perf);performance_visual();break;
   case UiMode::Synth:{
    if(perf.source_select()){source_list(p,perf);source_detail(p,perf);break;}
    const bool monitor=perf.synth_monitor()!=Performance::SynthMonitor::Engine;
    if(perf.layer_page())layer_picture(t,perf);
    else if(perf.kit_edit_page()){pads(p,perf);if(!monitor)kit_panel(p,perf);}
    else{synth_signal(p,t,perf);if(!monitor)synth(t,perf);}
    if(monitor)synth_monitor_picture(perf);
    break;
   }
   default:pads(p,perf);if(t.instrument==Instrument::DrumKit)kit_panel(p,perf);else performance_visual();break;
  }
  layout_reset();
  if(transition_.active()) composite_transition(now);

  // Transient spatial picker: only where SELECT really selects a track.
  // Musical pad grids and ordinary reading-order tables keep their meanings.
  if(repaint_body_ && perf.select_held() && perf.pad_role()==ui::PadRole::TrackSelect && !perf.modal_active()){
   fill(0,0,ui::Layout::body_y,480,ui::Layout::body_h,theme.background);
   layout_band(76,131,ui::Layout::body_y,ui::Layout::content_h);pads(p,perf);layout_reset();
  }
  if(perf.twin_dialog())twin_panel(perf);
  if(perf.composition_dialog()){
   for(unsigned side=0;side<2;++side)fill(side,0,ui::Layout::body_y,480,ui::Layout::content_h,theme.background);
   layout_band(64,178,ui::Layout::body_y,ui::Layout::content_h);
   composition_panel(p,perf);layout_reset();
  }
  if(perf.help_visible() && repaint_body_)hints(p,perf,t.mod_routes);
  help_was_=perf.help_visible();
  last_help_page_=perf.help_page();
  if(toast_active && !perf.modal_active() && !perf.help_visible() && repaint_body_)toast(toast_text,show_voice?theme.warn:perf.notice_error()?theme.red:theme.secondary);
  toast_was_=toast_active;
  toast_hash_=toast_hash;
  if(perf.modal_active() && !perf.twin_dialog() && !perf.composition_dialog() && !perf.browser_editing() && !perf.stretch_modal() && !perf.freeze_modal() && perf.pending_project()==Performance::ProjectAction::None)dialog(0,perf.confirmation_heading(),"TOP 1   CONFIRM          TOP 2   CANCEL",-1);
  if(perf.pending_project()!=Performance::ProjectAction::None)dialog(0,perf.pending_project()==Performance::ProjectAction::New?"Create empty project?":perf.pending_project()==Performance::ProjectAction::Recover?"Recover last autosave?":"Load saved project?","Unsaved edits will be replaced.",-1);
  if(perf.stretch_modal())dialog(0,"TIME STRETCH",perf.stretch_text(),perf.stretch_modal()==2?perf.stretch_progress_pct()/100.0f:-1.0f);
  if(perf.freeze_modal())dialog(0,"TRACK FREEZE",perf.freeze_text(),perf.freeze_progress_pct()/100.0f);
  // Body and footer have disjoint clipping regions. No snapshot or
  // restoration of body pixels is required while touching multiple knobs.
  clip_y(ui::Layout::legend_y,ui::Layout::height);
  if(!initialized_ || theme_changed){
   for(unsigned side=0;side<2;++side)fill(side,0,ui::Layout::legend_y,ui::Layout::width,ui::Layout::legend_h,theme.background);
   blank_knobs_=0xff;
  }
  knob_legend(p,perf);
  if(repaint_knobs_)knobs(p,perf,now);
  clip_y();
  for(unsigned i=0;i<8;++i){previous_[i]=perf.knob_value(i);if(overlay_mask&(1u<<i)){previous_origin_[i]=perf.knob_origin(i).key();previous_live_[i]=perf.knob_display_value(i);}}overlay_mask_was_=overlay_mask;turning_mask_was_=perf.knob_turning_mask();initialized_=true;prev_dialog_=dialog_up;last_ms_=now;last_mode_=int(perf.mode());last_track_=int(perf.selected_track());last_context_=context;
 }
}
