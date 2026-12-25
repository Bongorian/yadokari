// UiRenderer member. Two shared line boxes, identical on both LCDs.
 // UI/control path: compact code on both host and Circle, independent of DSP.
#if defined(__GNUC__) && !defined(__clang__)
 __attribute__((optimize("Os"),noinline))
#endif
 void header(unsigned side,const char* name,const Performance& perf,const ProjectState& p){
  const auto refusal=perf.layer_warning();const bool mode_status=perf.multitimbral() || refusal!=LayerReason::Ready;
  unsigned rec_track=perf.note_recording()?perf.note_record_track():perf.selected_track();bool replace=p.ui.note_replace && track_at(p,p.clips[rec_track].pattern,rec_track).instrument!=Instrument::DrumKit;

  const auto family=perf.family_control();
  // Each status has one owner. Background info must never cover recording or warnings.
  fill(side,4,47,472,17,theme.surface);
  if(!side){
   fill(side,5,25,3,16,theme.accent);
   scrolling_label(side,14,ui::centered_text_y(Font::Heading,23,20),name,theme.text,Font::Heading,128);
   for(unsigned i=0;i<6;++i){
    const auto status=perf.status_control(i);
    const uint32_t ink=status.action==StatusAction::Record?theme.danger:i==0?theme.motion:theme.accent;
    icon(side,143+int(i)*19,26,status.icon,status.selected?ink:theme.dim,i==0 && status.selected);
    if(i && i<5 && status.selected)fill(side,147+int(i)*19,42,6,2,ink);
   }
   const auto transport_status=perf.status_control(0);
   const bool recording=perf.scene_take_requested() || (transport_status.selected && transport_status.action==StatusAction::Record);
   const bool armed=perf.note_recording();
   const char* transport=perf.counting_in()?"Count in":armed && replace?(perf.playing()?"Replace":"Rep armed"):
      recording?"Recording":armed?"Rec armed":perf.multitimbral()?"MODULE":perf.playing()?"Playing":"Stopped";
   const uint32_t ink=recording || armed?theme.danger:perf.multitimbral() || perf.counting_in()?theme.warn:perf.playing()?theme.motion:theme.secondary;
   fill(side,265,23,82,20,recording?theme.danger:theme.raised);
   centered_label(side,265,23,82,20,transport,recording?theme.background:ink);
   value(side,353,ui::centered_text_y(Font::Number,23,20),65,p.tempo,theme.text,Font::Number,0);
   label_band(side,426,23,44,20,"BPM",theme.secondary);
   label_band(side,12,47,42,17,"TRACK",theme.secondary);
   number_band(side,54,47,24,17,perf.selected_track()+1,theme.accent,Font::Body,0);
   fill(side,89,50,1,11,theme.border);
   label_band(side,101,47,62,17,"PATTERN",theme.secondary);
   number_band(side,163,47,26,17,p.active_pattern+1,theme.text,Font::Body,0);
   fill(side,201,50,1,11,theme.border);
   label_band(side,213,47,38,17,"CLIP",theme.secondary);
   number_band(side,251,47,26,17,p.clips[perf.selected_track()].pattern+1,theme.text,Font::Body,0);
   fill(side,289,50,1,11,theme.border);
   if(perf.twin_status()!=TwinStatus::Empty)
    label_band(side,301,47,170,17,perf.twin_queued()?"TWIN / NEXT BAR":twin_status_name(perf.twin_status()),perf.twin_status()==TwinStatus::Stale?theme.warn:theme.teal);
   else if(perf.pending_clip(perf.selected_track())>=0){
    label_band(side,301,47,70,17,"QUEUED",theme.warn);
    number_band(side,376,47,32,17,perf.pending_clip(perf.selected_track())+1,theme.warn,Font::Body,0);
   }else if(!perf.twin_dialog() && !perf.composition_dialog()){
    if(perf.keyboard_pinned() && perf.pad_role()==ui::PadRole::Notes){
     KnobValue pinned;pinned.append("KEYS > TRACK");pinned.number(perf.keyboard_track()+1,0);
     label_band(side,301,47,170,17,pinned.text,theme.accent);
    }else label_band(side,301,47,170,17,perf.pad_hint(),theme.secondary);
   }
   return;
  }
  const char* flag=perf.mode()==UiMode::Sampler && (perf.sampler_page()==1 || perf.sampler_page()==3)?"NEXT TRIGGER":
      perf.mode()==UiMode::Step && perf.note_edit()?"NOTE EDIT":perf.mode()==UiMode::Settings && perf.update_confirm_pending()?"UPDATE?":nullptr;
  icon(side,10,26,family.icon,theme.accent);
  const int left=family.icon?30:10;
  scrolling_label(side,left,ui::centered_text_y(Font::Heading,23,20),name,theme.text,Font::Heading,(flag?201:300)-left);
  if(flag)badge(side,202,23,99,flag,theme.warn);
  centered_label(side,303,23,64,20,page_family_name(perf.mode()),theme.secondary);
  const char* state=perf.diagnostics().input_resync?"Press button":!perf.audio_available()?"No audio":
      perf.visual().invalid_audio?"Audio fault":refusal!=LayerReason::Ready?"LAYER REFUSED":
      perf.visual().layer_failure[perf.selected_track()]==unsigned(LayerReason::Cost)?"DSP budget":(perf.visual().limiter_main>0.01f || perf.visual().limiter_cue>0.01f)?"Limiter":
      perf.warning()?"Warning":
      perf.note_repeat_mode()==2?"ARP":
      perf.note_repeat_mode()==1?"REPEAT":
      perf.performance_fx_latched()?"FX LATCH":
      perf.fx_active()?"FX active":track_at(p,p.active_pattern,perf.selected_track()).frozen_asset<kSampleAssets?"FROZEN":
      perf.mode()==UiMode::Diagnostics?"USB":
      perf.newer_preset_revision[perf.selected_track()]?"NEW REV":
      perf.embedded_preset_fallback[perf.selected_track()]?"EMBEDDED":
      perf.library_catalog_controls()?"TRACK":
      perf.mode()==UiMode::Browser || perf.mode()==UiMode::Routing?"MAIN/CUE":
      perf.mode()==UiMode::Project?(perf.midi_capture_state()?"MIDI REC":"PROJECT"):
      perf.mode()==UiMode::Settings?"LOCAL":
      perf.mode()==UiMode::Mixer || perf.mode()==UiMode::Effects || perf.mode()==UiMode::Modulation || perf.mode()==UiMode::Perform?"48 kHz":live_poly_capable(track_at(p,p.active_pattern,perf.selected_track()).instrument)?"LIVE POLY":"MONO";
  const bool fault=perf.visual().invalid_audio || perf.warning();
  const bool caution=perf.diagnostics().input_resync || !perf.audio_available() || refusal!=LayerReason::Ready ||
     perf.visual().layer_failure[perf.selected_track()]==unsigned(LayerReason::Cost) ||
     perf.visual().limiter_main>0.01f || perf.visual().limiter_cue>0.01f || perf.fx_active();
  fill(side,370,23,106,20,theme.raised);
  centered_label(side,370,23,106,20,state,fault?theme.danger:caution?theme.warn:theme.secondary);

  KnobValue detail;
  uint32_t detail_color=theme.secondary;
  if(mode_status){
   detail.append(refusal!=LayerReason::Ready?layer_short_reason(refusal):"MIDI IN > TRACKS");detail_color=theme.warn;
  }else if(perf.counting_in()){
   detail.append("COUNT IN");detail.number(perf.count_beat(),0);detail_color=theme.warn;
  }else if(replace && perf.note_recording()){
   detail.append("REPLACE TRACK");detail.number(perf.note_record_track()+1,0);detail_color=theme.warn;
  }else if(perf.mode()==UiMode::Sampler && !perf.modal_active() && !perf.help_visible()){
   unsigned dt,ds;int dp;perf.record_destination(dt,ds,dp);
   detail.append("DEST T");detail.number(dt+1,0);detail.append(dp>=0?"PAD":"SLOT");detail.number(dp>=0?unsigned(dp+1):ds,0);
   if(perf.live_recording())detail_color=theme.danger;
  }else if(perf.bake_current())detail.append("BAKE WORKFLOW");
  else{
   label_band(side,10,47,24,17,"4-D",theme.accent);
   label_band(side,38,47,136,17,perf.encoder_action(),theme.text);
  }
  if(*detail.text)label_band(side,10,47,163,17,detail.text,detail_color);
  fill(side,175,50,1,11,theme.border);
  label_band(side,184,47,16,17,"IN",theme.secondary);
  number_band(side,201,47,27,17,perf.device_settings().input_db,theme.text,Font::Small,0);
  label_band(side,233,47,19,17,"dB",theme.secondary);
  for(unsigned ch=0;ch<2;++ch)level_meter(side,258,51+int(ch)*6,76,3,meter_amount(perf.visual().input_lr[ch]),theme.accent);
  label_band(side,346,47,30,17,"OUT",theme.secondary);
  level_meter(side,385,54,85,4,meter_amount(perf.visual().master_peak),theme.accent);
 }
