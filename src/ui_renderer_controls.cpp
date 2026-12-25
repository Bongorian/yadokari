// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "ui/route_display.h"
#include "layer_controls.h"
namespace groove {
auto UiRenderer::draw_visual(unsigned side,const VisualDeclaration& declaration,const VisualData& data,const Performance& perf,uint64_t token,int x,int y,int w,int h) -> void{unsigned key=(unsigned(declaration.element)<<12)|(unsigned(declaration.source)<<6)|unsigned(declaration.model);key^=(perf.selected_track()<<16)^unsigned(perf.visual().generation*16777619u)^(perf.editing_pattern()<<24);key^=perf.visual_source()<<20;auto shown=visual_motion_[side].update(key,token,perf.ui_time(),data,perf.visual_settings().motion!=ui::Motion::Off && data.live,declaration.element==VisualElement::Ring || declaration.source==VisualSource::WavetableScan);visual_element(side,x,y,w,h,declaration,shown,theme.accent);}
auto UiRenderer::toast(const char* text,uint32_t color) -> void{rounded(1,14,74,452,34,ui::Geometry::button,theme.background,250);outline(1,14,74,452,34,ui::Geometry::button,theme.border);fill(1,19,81,3,20,color);label(1,30,ui::centered_text_y(Font::Small,74,34),text,color,Font::Small,424);}
auto UiRenderer::hints(const ProjectState& p,const Performance& perf,const SoundModRoutes& routes) -> void{
  if(perf.page_map()){
   static_assert(kPageDescriptorCount==4*Performance::map_rows);
   for(unsigned side=0;side<2;++side){
    fill(side,4,67,472,ui::Layout::content_end-67,theme.background);
    label_band(side,12,68,212,28,side?"11 - 20":"PAGE MAP    01 - 10",theme.text,Font::Heading);
    const char* hint=side?"PUSH TO OPEN / RELEASE TO CANCEL":"TURN OR USE 4-D ARROWS";
    aligned_band(side,225,68,243,28,hint,theme.secondary,Font::Small,ui::TextAlign::Right);
    for(unsigned i=0;i<2*Performance::map_rows;++i){
     const unsigned n=2*Performance::map_rows*side+i;
     const auto mode=UiMode(n);
     const bool focus=n==perf.page_cursor();
     const int x=10+int(i/Performance::map_rows)*233,y=96+int(i%Performance::map_rows)*25;
     fill(side,x,y,227,22,focus?theme.accent:theme.surface);
     const auto ink=focus?theme.background:theme.text;
     const auto dim=focus?theme.background:theme.secondary;
     if(mode==perf.mode())fill(side,x,y+3,4,16,focus?theme.background:theme.accent);
     number_band(side,x+7,y,19,22,n+1,dim,Font::Small,0);
     label_band(side,x+37,y,116,22,page_descriptor(mode)->name,ink,Font::Body);
     aligned_band(side,x+154,y,65,22,page_family_name(mode),dim,Font::Small,ui::TextAlign::Right);
    }
   }
   return;
  }
  ui::PageAdvice lines;
  lines.add(perf.encoder_hint());lines.add(perf.pad_hint());
  if(perf.mode()==UiMode::Scene)lines.add("Tap the queued Scene pad again to cancel before the bar");
  if(perf.keyboard_pinned()){
   KnobValue pinned;pinned.append("Keyboard plays track");pinned.number(perf.keyboard_track()+1,0);lines.add(pinned.text);
  }
  if(perf.on_perform_page(PerformTools)){
   lines.add("RECORDING: Set the source and capture audio");
   lines.add("FX MAP: Inspect this track's path and edit its effects");
   lines.add("MIDI MODULE: Open external control settings");
  }
  if(perf.audio_page() || perf.recording_page())lines.add("FILE: Show recordings or clip source / PAGE LEFT: Return");
  if(perf.mode()==UiMode::Song)lines.add(perf.scene_take_requested()?"SHIFT + TOP 5: Keep the take and continue playing":"SHIFT + TOP 5: Edit this track in this section only");
  if(perf.mode()==UiMode::Synth && routes.count){
   KnobValue heading;heading.append("SOUND MOD ROUTES");heading.number(routes.count,0);lines.add(heading.text);
   for(unsigned i=0;i<routes.count;++i){
    const auto& route=routes.rows[i];const auto* target=target_descriptor(route.parameter);
    KnobValue line;line.number(i+1,0);line.append(mod_source_name(route.source));line.append(">");line.append(target?target->name:"?");lines.add(line.text);
   }
  }
  for(unsigned i=0;i<page_advice.count;++i)lines.add(page_advice.lines[i]);
  const auto wrap=[&](int first){
   unsigned row=0;
   for(unsigned item=0;item<lines.count;++item){
    const char* src=lines.lines[item];
    while(*src){
     char line[160]{};unsigned n=0,last_space=0;
     while(n<sizeof(line)-1 && src[n]){
      line[n]=src[n];
      if(ui::text_width(line,Font::Small)>430){line[n]=0;break;}
      if(src[n]==' ')last_space=n;
      ++n;
     }
     if(src[n] && last_space){n=last_space;line[n]=0;}
     if(!n)break;
     if(first>=0 && row>=unsigned(first) && row<unsigned(first)+9){
      unsigned local=row-unsigned(first);
      label(0,22,93+int(local)*14,line,theme.text,Font::Small,434);
     }
     src+=n;while(*src==' ')++src;++row;
    }
   }
   return row;
  };
  const unsigned rows=wrap(-1);
  const int total=1+int((rows+8)/9);
  int page=perf.help_page()%total;if(page<0)page+=total;
  const bool controls=page==total-1;
  for(unsigned side=0;side<2;++side){
   fill(side,4,66,472,ui::Layout::content_end-66,theme.background);
   fill(side,10,67,460,24,theme.surface);
   fill(side,10,67,3,24,theme.accent);
   label_band(side,20,67,170,24,side?(controls?"KNOBS":"SHORTCUTS"):(controls?"TOP BUTTONS":"PAGE HELP"),theme.text,Font::Heading);
   KnobValue where;where.append("TURN 4-D");where.append("/");where.number(page+1,0);where.append("/");where.number(total,0);
   aligned_band(side,190,67,268,24,where.text,theme.accent,Font::Small,ui::TextAlign::Right,ui::TextKind::Cell);
  }
  if(!controls){
   wrap(page*9);
   const bool groups=perf.mode()==UiMode::Routing && perf.routing_fx_page();
   KnobValue history;history.append("EVENTS: UNDO");history.append(perf.undo_target());history.append("/ SHIFT: REDO");
   const char* shortcuts[]={
    groups?"A-H: Select group bus":"A-H: Select track / hold for Mixer Peek",
    groups?"":"Release A-H: Return to original track and page",
    groups?"":"MUTE / SOLO + A-H: Mute / solo track",
    "SELECT + KEYBOARD: Pin / release playing track",
    "PAGE LEFT / RIGHT: Back / forward",
    "Hold both PAGE arrows: Home / return",
    history.text,
    "SELECT + EVENTS: Undo take / add SHIFT: Redo",
    "Turn 4-D: Inspect Top buttons and knobs"
   };
   unsigned row=0;
   for(auto shortcut:shortcuts)if(*shortcut)label(1,22,93+int(row++)*14,shortcut,theme.text,Font::Small,434);
   return;
  }
  bool any_knob=false;
  for(unsigned i=0;i<8;++i){
   const auto button=perf.soft_presentation(i);
   const char* knob=perf.knob_label(i);
   const int y=92+int(i)*14;
   for(unsigned side=0;side<2;++side){
    const char* name=side?knob:button.label;
    if(!*name)continue;
    const bool selected=!side && perf.soft_selected(i);
    const bool enabled=side || perf.soft_enabled(i);
    const auto ink=!enabled?theme.disabled:selected?theme.accent:theme.text;
    if(i%2==0 || selected)fill(side,10,y,460,14,selected?theme.raised:theme.surface);
    number_band(side,17,y,20,14,i+1,enabled?theme.accent:theme.disabled,Font::Small,0);
    label_band(side,51,y,229,14,name,ink);
    if(side){
     any_knob=true;
     const auto shown=formatted_knob(p,perf,i);
     aligned_band(1,282,y,175,14,shown.text,theme.text,Font::Small,ui::TextAlign::Right,ui::TextKind::Cell,false,true);
    }else if(!enabled || selected){
     aligned_band(0,282,y,175,14,!enabled?"UNAVAILABLE":"SELECTED",ink,Font::Small,ui::TextAlign::Right);
    }
   }
  }
  if(!any_knob)label(1,22,100,"No knobs assigned on this page",theme.secondary,Font::Small,434);
  label(0,20,204,"TURN 4-D: PAGE GUIDE",theme.accent,Font::Small,438);
  label(1,20,204,"SHIFT + PAGE RIGHT + 4D PUSH: PAGE MAP",theme.secondary,Font::Small,438);
 }
auto UiRenderer::soft_keys(const Performance& perf) -> void{
 for(unsigned i=0;i<8;++i){
  const auto control=perf.soft_presentation(i);
  if(!*control.label && !control.icon)continue;
  const unsigned side=i/4;
  const int x=4+int(i%4)*120;
  const bool chosen=perf.soft_selected(i),enabled=perf.soft_enabled(i);
  const bool confirm=enabled && perf.modal_active() && (!perf.browser_editing() || perf.browser_confirmation()) && !i && !perf.modal_progress();
  const uint32_t ink=chosen?theme.background:!enabled?theme.disabled:confirm?theme.warn:theme.text;
  // A solid tab is the active page. Disabled actions have no key face.
  if(chosen || enabled)fill(side,x,2,112,18,chosen?theme.accent:theme.raised);
  if(chosen)fill(side,x+48,20,16,2,theme.accent);
  if(confirm)fill(side,x,18,112,2,theme.warn);
  const int width=ui::text_width(control.label,Font::Small);
  const int symbol=control.icon && width<=92?18:0;
  const int left=x+(width+symbol<112?(112-width-symbol)/2:0);
  if(symbol)icon(side,left,4,control.icon,ink);
  label_band(side,left+symbol,2,x+112-left-symbol,18,control.label,ink);
 }
}
auto UiRenderer::knob_legend(const ProjectState& p,const Performance& perf) -> void{
  const auto mask=perf.knob_overlay_mask();
  using L=ui::Layout;
  constexpr int y=L::legend_y,w=L::cell_w;
  const auto face=ui::mix(theme.surface,theme.raised,144);
  for(unsigned i=0;i<8;++i){
   const unsigned side=i/4;
   const int x=int(i%4)*L::cell_pitch+L::gutter;
   // The footer is isolated from page transitions. Clear a vacated slot
   // once, and leave unassigned slots and gutters untouched on later frames.
   const uint8_t bit=uint8_t(1u<<i);
   const char* name=perf.knob_label(i);
   if(!*name && !(mask&bit)){
    if(!(blank_knobs_&bit))fill(side,x,y,w,L::legend_h,theme.background);
    blank_knobs_|=bit;
    continue;
   }
   blank_knobs_&=uint8_t(~bit);
   if(mask&bit){
    fill(side,x,y+L::overlay_h,w,L::legend_h-L::overlay_h,theme.background);
    continue;
   }
   fill(side,x,y,w,L::legend_h,face);
   aligned_band(side,x,y,w,17,name,theme.secondary,Font::Small,ui::TextAlign::Center,ui::TextKind::Cell,false,true);
   const auto shown=formatted_knob(p,perf,i);
   const auto font=ui::text_width(shown.text,Font::Knob)<=w-4?Font::Knob:
                   ui::text_width(shown.text,Font::Body)<=w-4?Font::Body:Font::Small;
   aligned_band(side,x+2,y+17,w-4,26,shown.text,theme.text,font,ui::TextAlign::Center,ui::TextKind::Cell,false,true);
   const auto id=perf.knob_parameter(i);
   const auto* target=id?target_descriptor(id):nullptr;
   const float value=ui::clamp01(perf.knob_display_normalized(i));
   if(target && target->minimum<0 && target->maximum==-target->minimum){
    const int offset=int(value*w+.5f)-w/2;
    fill(side,x,y+L::overlay_h,w,2,theme.border);
    if(offset)fill(side,x+w/2+(offset<0?offset:0),y+L::overlay_h,offset<0?-offset:offset,2,theme.accent);
    fill(side,x+w/2-1,y+L::overlay_h-2,2,4,theme.secondary);
   }else progress(side,x,y+L::overlay_h,w,2,value,theme.accent);
  }
 }
auto UiRenderer::knobs(const ProjectState& p,const Performance& perf,uint64_t now) -> void{
  unsigned mask=perf.knob_overlay_mask();
  for(unsigned i=0;i<8;++i)if(mask&(1u<<i)){
   unsigned side=i/4;int x=int(i%4)*ui::Layout::cell_pitch+ui::Layout::gutter;float amount=perf.knob_normalized(i),dt=float(now-last_ms_);
   if(!initialized_ || !context_matches_ || !(overlay_mask_was_&(1u<<i)) || perf.visual_settings().motion==ui::Motion::Off)smooth_[i]=amount;
   else{smooth_[i]+=(amount-smooth_[i])*ui::clamp01(dt/60);if(fabsf(smooth_[i]-amount)<.0001f)smooth_[i]=amount;}
   uint16_t parameter=perf.knob_parameter(i);const auto* pd=parameter?target_descriptor(parameter):nullptr;
   float live=smooth_[i];if(pd && perf.visual().sample && ((parameter>=64 && parameter<=66) || perf.visual().pattern[perf.selected_track()]==p.active_pattern))live=perf.knob_display_normalized(i);
   fill(side,x,ui::Layout::overlay_y,112,ui::Layout::overlay_h,theme.surface);
   const auto arc=(perf.knob_turning_mask()&(1u<<i))?theme.motion:theme.accent;
   fill(side,x,ui::Layout::overlay_y,112,14,arc);
   aligned_band(side,x+1,ui::Layout::overlay_y,110,14,perf.knob_label(i),theme.background,Font::Small,ui::TextAlign::Center,ui::TextKind::Cell,false,true);
   auto shown=formatted_knob(p,perf,i);
   const auto origin=perf.knob_origin(i);
   if(origin.sources){
    auto edited=formatted_knob(p,perf,i,true);
    KnobValue base_line;base_line.append("SET");base_line.append(edited.text);
    KnobValue live_line;
    if(origin.sources&FromControlAll)live_line.append("CTRL ALL");
    else if(origin.sources&FromLock){
     if(origin.track!=perf.selected_track()){
      live_line.append("T");live_line.number(float(origin.track+1),0);
      live_line.append("L");live_line.number(float(origin.step+1),0);
     }else{live_line.append("LOCK");live_line.number(float(origin.step+1),0);}
    }
    else if(origin.sources&FromMacro)live_line.append("MACRO");
    else if(origin.sources&FromSoundRoute)live_line.append("MOD");
    else if(origin.sources&FromGesture)live_line.append("GEST");
    else if(origin.sources&FromAutomation)live_line.append("AUTO");
    else live_line.append("MORPH");
    live_line.append(shown.text);
    aligned_band(side,x+2,ui::Layout::overlay_y+14,108,14,base_line.text,theme.secondary,Font::Small,ui::TextAlign::Center,ui::TextKind::Cell,false,true);
    aligned_band(side,x+2,ui::Layout::overlay_y+29,108,15,live_line.text,theme.accent,Font::Small,ui::TextAlign::Center,ui::TextKind::Cell,false,true);
    continue;
   }
   const bool numeric=shown.digits[0];const char* value=numeric?shown.digits:shown.text;Font face=numeric?Font::Knob:Font::Body;
   if(numeric && ui::text_width(value,face)>89)face=Font::Body;
   int width=ui::text_width(value,face);
   if(width>89){face=Font::Small;width=ui::text_width(value,face);}
   if(width>89)width=89;
   Font unit_face=Font::Body;int unit_width=numeric?ui::text_width(shown.unit,unit_face):0;
   int radius=12;if(width+unit_width+31>108){unit_face=Font::Small;unit_width=numeric?ui::text_width(shown.unit,unit_face):0;}if(width+unit_width+31>108)unit_width=0;
   if(width+29>108)radius=width+19<=108?8:5;
   int group_width=radius*2+5+width+(unit_width?unit_width+2:0),left=x+(112-group_width)/2;
   arc270(side,left+radius,ui::Layout::overlay_y+30,radius,live,pd && pd->minimum<0,arc);
   int vx=left+radius*2+5;
   if(numeric)label_band(side,vx,ui::Layout::overlay_y+14,width,31,value,theme.text,face);
   else scrolling_label(side,vx,ui::centered_text_y(face,ui::Layout::overlay_y+14,31),value,theme.text,face,width);
   if(unit_width)label_band(side,vx+width+2,ui::Layout::overlay_y+20,unit_width,23,shown.unit,theme.secondary,unit_face);

  }
 }
auto UiRenderer::formatted_knob(const ProjectState& p,const Performance& perf,unsigned i,bool base) -> KnobValue{
  KnobValue out;const char* name=perf.knob_label(i);float raw=base?perf.knob_value(i):perf.knob_display_value(i);uint16_t parameter=perf.knob_parameter(i);
  if(parameter==engine_target(Instrument::Wavetable,WavetableTable)){
   unsigned table=unsigned(raw);
   if(table<kWavetableFirstAsset){constexpr const char* names[]={"AKWF","REED","PRISM"};out.append(names[table]);}
   else{out.append("ASSET ");out.number(float(table-kWavetableFirstAsset+1),0);}
   return out;
  }
  if(perf.composition_dialog()==3){if(i==7)out.append(raw==int(BlockAction::Move)?"MOVE":raw==int(BlockAction::Clear)?"CLEAR":"COPY");else out.number(raw,0);return out;}
  if(perf.composition_dialog()==2){if(i==0)out.number(raw,0);return out;}
  if(perf.composition_dialog()){if(i==0){static const char* names[]={"THIN","TRANSPOSE","DROP TRACK"};out.append(names[unsigned(perf.variation_options().kind)]);}else if(i==1){out.number(raw,0);if(perf.variation_options().kind==PatternVariation::Thin)out.append("%");else if(perf.variation_options().kind==PatternVariation::Transpose)out.append("st");}return out;}
  if(perf.mode()==UiMode::Clip && !perf.clip_follow_page() && perf.shifted() && i==7){out.append(perf.copy_track_only()?"TRACK ONLY":"ALL");return out;}
  if(perf.mode()==UiMode::Generate && perf.generate_page()==5){if(i==2)out.append(perf.harmony_mode()==HarmonyMode::Bass?"BASS":"ARP");else if(i<2)out.number(raw,0);return out;}
  if(perf.twin_dialog()){if(perf.twin_dialog()!=1 || i>=6)return out;if(i<2){char note[12];pitch_name(unsigned(raw),note);out.append(note);}else{out.number(raw,0);if(i>=4)out.append("ms");else if(i==2)out.append("st");}return out;}
  if(parameter==11){out.append(raw>=.5f?"ON":"OFF");return out;}
  if(parameter==12){out.append(kLfoDivisions[unsigned(raw)<12?unsigned(raw):6]);return out;}
  if(perf.layer_page()){
   unsigned page=perf.layer_edit_page();if(i==7){out.append(kLayerEditPages[page]);return out;}
   if(page==4 && i==5){out.append(raw>=.5f?"ON":"OFF");return out;}
   const auto& layer=track_at(p,p.active_pattern,perf.selected_track()).layer;
   if((page==2 || page==3) && perf.layer_cursor()<layer.count){unsigned type=unsigned(layer.parts[perf.layer_cursor()].fx.inserts[(page-2)*4]);if(i==3){const auto* fx=fx_descriptor(unsigned(raw));out.append(fx?fx->name:"UNKNOWN");return out;}if(i==4 || i==5){const char* choice=fx_choice_name(type,i-3,raw);if(choice && *choice){out.append(choice);return out;}}}
  }
  if(perf.step_attribute_knob(i)){out.append(raw>=.5f?"ON":"OFF");return out;}
  if(perf.input_values()){if(i==4 && !perf.step_chord_editor()){out.number(raw*100,0);out.append("%");return out;}if(i==1){char pitch[12];pitch_name(unsigned(raw),pitch);out.append(pitch);}else if(i==2)out.append(scale_name(unsigned(raw)));else if(i==6)out.append(chord_shape_definition(unsigned(raw)).name);else if(i==7){static const char* inversions[]={"ROOT","INV 1","INV 2","INV 3"};out.append(inversions[unsigned(raw)%4]);}else{out.number(raw,0);if(i==0)out.append("bpm");if(i==5)out.append("t");}return out;}
  if(perf.mode()==UiMode::Settings){out.append(perf.setting_text(perf.settings_cursor()));return out;}
  if(perf.vowel_page() && !perf.vowel_voice() && perf.vowel_ready()){
   if(i==4){out.append(talk_body_name(talk_model(perf.vowel_fx())));return out;}
   if(i==5){out.append(talk_external(perf.vowel_fx())?"INPUT":"TRACK");return out;}
  }
  if(perf.vowel_page() && i<4){
   char value[24];const bool percent=i<2 || i==3 || perf.vowel_target(i)==engine_target(Instrument::Chimera,ChimeraBreath);
   format_value(value,raw*(percent?100:1),!percent && perf.vowel_voice()?1:0);
   out.append(value);if(percent)out.append("%");return out;
  }
  if(perf.vocoder_page() && i<2){if(const char* choice=fx_choice_name(19,i+1,raw))out.append(choice);return out;}
  if(perf.vocoder_page() && i==2){char mix[24];format_value(mix,raw*100,0);out.append(mix);out.append("%");return out;}
  if(perf.recording_page()){
   if(i==0){char source[32];out.append(audio_input_name(perf.capture_source(),source));}
   else if(i==1){out.number(100*raw,0);out.append("%");}
   else out.number(raw,0);
   return out;
  }
  if(perf.browser_editing()){if(perf.preset_fx_editing() && (i==2 || i==3)){out.append((i==2?perf.browser().edit.include_fx:perf.browser().edit.duplicate)?"ON":"OFF");return out;}const auto& edit=perf.browser().edit;if(!i)out.number(edit.cursor+1,0);else{char ch[2]={edit.name[edit.cursor],0};out.append(!ch[0]?"End":ch[0]==' '?"Space":ch);}return out;}
   if(parameter==engine_target(Instrument::Chimera,ChimeraSceneSpeak)){out.append(raw>=.5f?"ON":"OFF");return out;}
   if(parameter==engine_target(Instrument::Chimera,ChimeraTalkOutput)){
    if(raw<1)out.append("OFF");
    else{char track[24];format_value(track,raw,0);out.append("TRACK");out.append(track);}
    return out;
   }
   if(engine_target(parameter)){
    const auto inst=target_engine(parameter);const auto local=target_local(parameter);
    const auto* d=engine_parameter(inst,local);
    if(d && d->choice_count){out.append(d->choices[unsigned(raw)<d->choice_count?unsigned(raw):0]);return out;}
    if(d && d->ui.type==EngineParameterType::Boolean){out.append(raw>=.5f?"ON":"OFF");return out;}
    if(inst==Instrument::Fm6 && raw<0 && (local==0 || local==17 || local==18)){
     out.append(local==0?"EMBEDDED":"PATCH");return out;
    }
   }
   if(perf.native_synth_page() && parameter==engine_target(Instrument::Texture,0)){static const char* modes[]={"GRANULAR","STRETCH","LOOP DELAY","SPECTRAL"};out.append(modes[unsigned(raw)%4]);return out;}
   if(perf.native_synth_page() && parameter==engine_target(Instrument::Texture,11)){static const char* quality[]={"32k 16b ST","32k 16b MO","16k 8b ST","16k 8b MO"};out.append(quality[unsigned(raw)%4]);return out;}
   if(perf.native_synth_page() && parameter==632){unsigned source=unsigned(raw),track=capture_track(source);if(source>=53){char group[]={ 'G','r','o','u','p',' ',char('A'+source-53),0};out.append(group);}else{out.append(source==1?"Line In":capture_name(source));if(track<16)out.number(track+1,0);}return out;}
   if(perf.native_synth_page() && (parameter==engine_target(Instrument::Texture,10) || parameter==engine_target(Instrument::Texture,12) || parameter==engine_target(Instrument::Texture,13))){out.append(raw>=.5f?"ON":"OFF");return out;}
   if(perf.native_synth_page() && perf.core_parameter(i)==engine_target(Instrument::Resonator,0)){static const char* names[]={"MODAL","SYMPATHETIC","INHARMONIC"};out.append(names[unsigned(raw)<3?unsigned(raw):0]);return out;}
   if(perf.native_synth_page() && perf.core_parameter(i)==engine_target(Instrument::Resonator,1)){out.number(float(1u<<unsigned(raw)),0);return out;}
   if(perf.mode()==UiMode::Clip && perf.clip_follow_page() && i==0){out.append(clip_follow_name(ClipFollowAction(unsigned(raw))));return out;}
   if(perf.mode()==UiMode::Clip && perf.clip_follow_page() && i==4 && raw==0){out.append("NONE");return out;}
   float displayed=raw;const char* unit="";unsigned precision=0;bool normalized=false;
   const bool kit=track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::DrumKit;
   const auto inst=track_at(p,p.active_pattern,perf.selected_track()).instrument;
   if(!perf.note_repeat_mode() && !perf.source_select() && perf.mode()==UiMode::Synth && perf.instrument_view()==3 &&
      inst>=Instrument::WaveSequence && inst<=Instrument::SpectralFreeze){
    const auto tail=engine_page_descriptor(unsigned(inst))->lab_tail;
    static const char* lanes[]={"Sample","Pitch","Timing","Gate","Shape","Step mod"};
    if(i==0)out.append(lanes[unsigned(raw)%6]);
    else if(i==5){if(raw==0)out.append("Master");else{out.append("Track");out.number(raw,0);}}
    else if(i==6 && perf.shifted()){static const char* notes[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};out.append(notes[unsigned(raw)%12]);}
    else if(i==7 && perf.shifted()){out.number(raw,0);out.append("ct");}
    else if(i==7 && tail==LabTail::Fold){auto d=instrument_control_display(inst,0,raw);out.number(d.value,d.precision);out.append(d.unit);}
    else {out.number(raw,0);if(i==4 || i==6)out.append("%");}
    return out;
   }
   if(perf.audio_page()){unit="";normalized=false;precision=(i>=3 && i<=6)?2:0;}
   else if(perf.native_synth_page()){const auto* d=target_descriptor(parameter);if(d){unit=d->unit;precision=d->precision;normalized=d->minimum==0 && d->maximum<=1;}}
   else if(perf.mode()==UiMode::Clip && perf.clip_follow_page()){unit=i==3?"%":"";}
   else if(perf.note_repeat_mode()){unit=i==2?"%":"";}
   else if(perf.mode()==UiMode::Synth && engine_target(parameter) &&
           target_engine(parameter)>=Instrument::WaveSequence && target_engine(parameter)<=Instrument::SpectralFreeze){
    const auto inst=target_engine(parameter);const unsigned local=target_local(parameter);
    if(inst==Instrument::SpectralFreeze && local==0){out.append(raw>=.5f?"Hold":"Track");return out;}
    auto d=instrument_control_display(inst,local,raw);displayed=d.value;unit=d.unit;precision=d.precision;
   }
   else if(perf.mode()==UiMode::Perform && perf.control_all() && perf.shifted() && i==0){unit="";}
   else if(kit && (perf.mode()==UiMode::Pad || perf.kit_edit_page())){normalized=i>=2 && i<=6;unit=normalized?"%":"";}
   else if(kit && perf.mode()==UiMode::Sampler && !perf.sampler_page()){normalized=i==2 || i==3;unit=normalized?"%":i==4?"x":"";precision=i==4?2:0;}
   else if(perf.mode()==UiMode::Step){unit=kit?(i==4 && !perf.shifted()?"%":i==3?(perf.shifted()?"t":"st"):""):(i==4 || (i==6 && perf.shifted())?"%":i==3 || i==6?"t":"");}
   else if(perf.mode()==UiMode::Perform && perf.performance_page()==4){normalized=i==0 || i==1 || i==4;unit=normalized?"%":"";}
   else if(perf.mode()==UiMode::Perform && perf.performance_page()==1){normalized=true;unit="%";}
   else if(perf.mode()==UiMode::Perform && perf.performance_page()==3 && i==0)unit="%";
   else if(perf.mode()==UiMode::Modulation && perf.modulation_page()){unsigned page=perf.modulation_page();if((page==1 && i==3) || (page==2 && (i==3 || i==4))){uint16_t id=page==1?track_at(p,p.active_pattern,perf.selected_track()).automation[perf.automation_lane()].parameter:p.macros[perf.macro_index()].routes[perf.macro_route()].parameter;auto mode=page==1?track_at(p,p.active_pattern,perf.selected_track()).automation[perf.automation_lane()].mode:p.macros[perf.macro_index()].routes[perf.macro_route()].mode;const auto d=ui::route_display(id,mode,raw);displayed=d.value;unit=d.unit;precision=d.precision;normalized=false;}if(page==3 && i==4){normalized=true;unit="%";}}
   else if(perf.mode()==UiMode::Sampler && perf.sampler_page()==1){unit=i==0 || i==1?"%":i==2?"x":i<7?"ms":"";normalized=i<2;precision=i<3?2:0;}
   else if(perf.mode()==UiMode::Sampler && perf.sampler_page()==2){normalized=track_at(p,p.active_pattern,perf.selected_track()).instrument!=Instrument::DrumKit && (i==1 || i==2);unit=normalized?"%":"";}    else if(perf.mode()==UiMode::Sampler && perf.sampler_page()==3){unit=i==0 || i==1 || i==4 || i==5?"%":i==3?"x":i>=6?"ms":"";normalized=i==0 || i==1 || i==4 || i==5;precision=i<2 || i==3?2:0;}    else if(perf.mode()==UiMode::Sampler && perf.sampler_page()==4){normalized=i==1 || i==2;unit=normalized?"%":"";}
   else if(perf.mode()==UiMode::Routing || (perf.mode()==UiMode::Browser && i>=4 && i<=6)){normalized=perf.mode()==UiMode::Browser || (perf.routing_fx_page()?(perf.group_send_page()?(i==1 || i==2 || i==3 || i==7):(i>=2 && i<=5)):(perf.shifted()?i==1:i<4));unit=normalized?"%":"";}
   else if(perf.mode()==UiMode::Sampler && i>=5){normalized=true;unit="%";}
   else if(perf.mode()==UiMode::Effects && perf.fx_page()==4){normalized=i>=2;unit=normalized?"%":"";}
   else if(perf.mode()==UiMode::Effects && perf.fx_page()==3){normalized=i%4!=0;unit=normalized?"%":"";}
   else if(perf.mode()==UiMode::Effects && perf.fx_page()==5){if(i==4 && perf.knob_parameter(i)){const auto* d=target_descriptor(perf.knob_parameter(i));unit=d->unit;precision=d->precision;normalized=true;}}
   else if(perf.mode()==UiMode::Effects && perf.fx_page() && i<7){const auto* d=target_descriptor(uint16_t((perf.fx_page()==2?87:70)+i));unit=d->unit;precision=d->precision;normalized=i==0 || i==5;}
   else if(perf.mode()==UiMode::Effects){normalized=i!=2;unit=i==2?"ms":"%";}
   else if(perf.layer_page()){unsigned page=perf.layer_edit_page();precision=page==0?(i==3 || i==4?2:0):page==1?0:2;}
   else if(perf.source_select()){if(i==2){displayed=raw;unit="";precision=0;}else if(i==4){displayed=raw;unit="";precision=0;}else if(i==5 || i==6){displayed=raw*100;unit="%";precision=0;}}
   else if(engine_target(parameter) && target_engine(parameter)==Instrument::FM){displayed=target_local(parameter)==0?fm_ratio(raw):fm_index(raw);unit=target_local(parameter)==0?"x":"rad";precision=2;}
   else if(engine_target(parameter) && engine_parameter(target_engine(parameter),target_local(parameter)) && engine_parameter(target_engine(parameter),target_local(parameter))->display==EngineDisplay::Native){const auto* d=target_descriptor(parameter);unit=d->unit;precision=d->precision;normalized=target_engine(parameter)==Instrument::Sampler && (target_local(parameter)==1 || target_local(parameter)==2);}
   else if(perf.core_parameter(i)){const auto* d=target_descriptor(perf.core_parameter(i));unit=d->unit;precision=d->precision;normalized=perf.core_parameter(i)!=8;}
   else if(perf.synth_parameter(i)){const auto* d=target_descriptor(perf.synth_parameter(i));unit=d->unit;precision=d->precision;normalized=perf.synth_parameter(i)!=8;}
   else if(perf.mode()==UiMode::Mixer || perf.mode()==UiMode::Perform || perf.mode()==UiMode::Modulation){unsigned id=i+1;if(perf.mode()==UiMode::Modulation){id=modulation_parameter_id(i,track_at(p,p.active_pattern,perf.selected_track()).lfo_sync>=.5f);}if(perf.mode()==UiMode::Perform && i==7 && name[0]=='P')id=9;const auto* d=target_descriptor(uint16_t(id));unit=d->unit;precision=d->precision;normalized=id!=8;}
   else if(perf.mode()==UiMode::Synth || perf.mode()==UiMode::Pad || perf.mode()==UiMode::Keyboard || perf.mode()==UiMode::Chord || perf.mode()==UiMode::Step){const auto t=track_at(p,p.active_pattern,perf.selected_track());if(i>=2 && i<=6 && !perf.wave_profile()){if(t.instrument==Instrument::FM){displayed=i==2?fm_ratio(raw):fm_index(raw);unit=i==2?"x":"rad";precision=2;}else{normalized=true;unit="%";}}}
   if(!perf.note_repeat_mode() && perf.control_all() && perf.mode()==UiMode::Perform && i+1==perf.control_all_parameter()){const auto* d=target_descriptor(uint16_t(i+1));displayed=raw*(d->maximum-d->minimum);}
   if(normalized)displayed*=100;
   if(perf.knob_touched(i) && perf.synth_fine_target(i) && precision<6)++precision;

   bool target_name=!perf.note_repeat_mode() && perf.mode()==UiMode::Modulation && ((perf.modulation_page()==1 && i==1) || (perf.modulation_page()==2 && i==2));
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Modulation && perf.modulation_page()==2 && i==2 && perf.shifted()){unsigned n=unsigned(raw);out.append(mod_source_name(ModSource(n<=unsigned(ModSource::Velocity)?n:0)));return out;}
   if(target_name){out.append(perf.parameter_name(uint16_t(raw)));return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Modulation && perf.modulation_page()==2 && i==5){static const char* modes[]={"Replace","Add","Multiply"};static const char* curves[]={"Linear","Slow","Fast","Smooth"};unsigned n=unsigned(raw);out.append(perf.shifted()?curves[n<4?n:0]:modes[n<3?n:0]);return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Modulation && perf.modulation_page()==2 && i==6){out.append(perf.shifted()?(raw>0?"Included":"Excluded"):(raw>0?"All tracks":"Track mask"));return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Modulation && perf.modulation_page()==2 && i==7 && perf.shifted()){out.append(raw>0?"Descending":"Ascending");return out;}
   if(perf.audio_page() && perf.audio_lane().kind!=TrackKind::Audio && i==2){static const char* lengths[]={"Bars","Pattern","Free"};out.append(lengths[unsigned(perf.audio_lane().length)]);return out;}
   if(perf.audio_page() && i==(perf.audio_lane().kind==TrackKind::Audio?7u:1u)){char input_name[32];out.append(audio_input_name(perf.audio_lane().source,input_name));return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Perform && perf.performance_page()==4 && i==2){static const char* rates[]={"1/8","1/16","1/32","1/64"};out.append(rates[perf.live_repeat_rate()%4]);return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Perform && perf.performance_page()==4 && i==3){static const char* names[]={"Off","Filter","Gate","Crush","Tape stop","Reverse","Tremolo","Isolator","Ring","Delay throw","Reverb throw","Freeze","Pitch dive","Pitch rise"};unsigned selected=unsigned(raw);out.append(names[selected<14?selected:0]);return out;}
   if(!perf.note_repeat_mode() && kit && perf.mode()==UiMode::Step && (i==1 || i==6 || i==7)){if(raw==0)out.append("Base");else if(i==7 && perf.shifted())out.append(raw==2?"Reverse":"Forward");else if(i==6 || i==7){out.number((raw-1)*100/(i==6?254:127),0);out.append("%");}else out.number(raw,0);return out;}
   if(!perf.note_repeat_mode() && !kit && perf.shifted()){
    if(i==1 && perf.mode()==UiMode::Step && track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::Sampler){
     if(raw==0)out.append("Base");else out.number(raw,0);
     return out;
    }
    if(i==1 && !__builtin_strcmp(name,"SOUND LOCK")){
     if(raw==kNoPreset)out.append("Base");else{out.append("Slot");out.number(raw+1,0);}
     return out;
    }
    if(perf.mode()==UiMode::Sampler && perf.sampler_page()==2){
     if(i==0 && raw==0){out.append("Base");return out;}
     if(i==7){out.append(raw<0?"Base":raw>0?"Reverse":"Forward");return out;}
    }
   }
   {auto choice=perf.fx_knob_control(i);if(choice.count){out.append(choice.values[fx_choice_index(raw,choice.count)]);return out;}}
   bool note_control=(name[0]=='N' && name[1]=='O' && name[2]=='T' && name[3]=='E' && !name[4]) || (perf.mode()==UiMode::Sampler && !kit && !perf.sampler_page() && i==0) || (perf.mode()==UiMode::Browser && i==2 && !perf.midi_browser());
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Effects && ((perf.fx_page()==3 && i%4==0) || (perf.fx_page()==4 && i==1))){out.append(track_insert_name(unsigned(raw)));return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Step && perf.shifted() && track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::DrumKit && (i==2 || i==4 || i==5)){if(raw==0)out.append("Base");else{out.number((raw-1)*100/127,0);out.append("%");}return out;}
   if(!perf.note_repeat_mode() && perf.mode()==UiMode::Sampler && perf.sampler_page()==2 && i==3 && track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::DrumKit){const char* names[]={"Single","Velocity","Round robin","Stack"};out.append(names[unsigned(raw)%4]);return out;}
   if(perf.mode()==UiMode::Modulation && perf.modulation_page()==3 && perf.shifted() && i==1 && raw==0){out.append("Off");}
   else if(perf.note_repeat_mode() && i==3){out.append(raw>0?"On":"Off");}
   else if(perf.note_repeat_mode()==2 && i==0){const char* names[]={"Up","Down","Up/down","Random"};out.append(names[unsigned(raw)%4]);}
   else if(perf.note_repeat_mode()){out.number(displayed,precision);if(*unit)out.append(unit);}
   else if(kit && perf.mode()==UiMode::Sampler && ((!perf.sampler_page() && i==5) || (perf.sampler_page()==2 && (i==5 || i==6)))){out.append(raw>0?"On":"Off");}
   else if(kit && (perf.mode()==UiMode::Pad || perf.kit_edit_page()) && perf.shifted() && i==7){const char* modes[]={"Single","Velocity","Round robin","Stack"};out.append(modes[unsigned(raw)%4]);}
   else if(perf.mode()==UiMode::Sampler && (perf.sampler_page()==1 || (kit && !perf.sampler_page())) && i==7){const char* names[]={"One-shot","Gate","Loop","Ping-pong"};out.append(names[unsigned(raw)%4]);}
   else if(note_control){static const char* notes[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};unsigned note=unsigned(raw);char spelling[8];const char* pitch=notes[note%12];unsigned n=0;while(*pitch)spelling[n++]=*pitch++;int octave=int(note/12)-1;if(octave<0){spelling[n++]='-';octave=-octave;}spelling[n++]=char('0'+octave);spelling[n]=0;out.append(spelling);}
   else if((perf.mode()==UiMode::Sampler && !kit && ((!perf.sampler_page() && (i==3 || i==4)) || (perf.sampler_page()==2 && i==7))) ||
           (perf.mode()==UiMode::Scene && i==2) || (perf.mode()==UiMode::Browser && !perf.midi_browser() && i==7) ||
           (perf.mode()==UiMode::Song && !perf.shifted() && (i==1 || i==2))){out.append(raw>0?"On":"Off");}
   else if(perf.mode()==UiMode::Routing && perf.routing_fx_page() && perf.group_send_page() && (i==0 || i==4 || i==5)){static const char* groups[]={"A","B","C","D","E","F","G","H"};static const char* outputs[]={"Off","Main","Cue","Both"};out.append(i==0?groups[perf.group_cursor()]:i==4?outputs[unsigned(raw)%4]:raw>0?"Assigned":"None");}
   else if(perf.mode()==UiMode::Routing && perf.routing_fx_page() && !perf.group_send_page() && (i==0 || i==1 || i==6 || i==7)){static const char* groups[]={"A","B","C","D","E","F","G","H"};static const char* outputs[]={"Off","Main","Cue","Both"};out.append(i==0?groups[perf.group_cursor()]:i==1?track_insert_name(unsigned(raw)):i==6?outputs[unsigned(raw)%4]:raw>0?"Assigned":"None");}
   else if(perf.mode()==UiMode::Routing && !perf.routing_fx_page() && perf.shifted() && (i==0 || i==2 || i==3)){static const char* groups[]={"A","B","C","D","E","F","G","H"};static const char* outputs[]={"Off","Main","Cue","Both"};out.append(i==0?groups[perf.group_cursor()]:i==2?outputs[unsigned(raw)%4]:raw>0?"Assigned":"None");}
   else if(perf.mode()==UiMode::Routing && !perf.routing_fx_page() && i>=4 && i<=6){const char* buses[]={"Off","Main","Cue","Both"};if(i==6){unsigned source=unsigned(raw),track=capture_track(source);out.append(capture_name(source));if(track<16 || source>=53)out.number(source>=53?source-52:track+1,0);}else out.append(buses[unsigned(raw)%4]);}
   else if(perf.mode()==UiMode::Scene && i==3){out.append(p.chain.mode==FollowMode::Sequential?"Sequence":p.chain.mode==FollowMode::Random?"Random":"No repeat");}
   else if(perf.mode()==UiMode::Scene && ((i==6 && !perf.shifted() && raw==0) || (i==7 && !perf.shifted() && raw<0))){out.append("Global");}
   else if(perf.mode()==UiMode::Scene && i==7 && perf.shifted()){const char* conditions[]={"Always","Fill","Not fill"};out.append(conditions[unsigned(raw)%3]);}
   else if(perf.mode()==UiMode::Effects && (perf.fx_page()==1 || perf.fx_page()==2) && i==6){if(raw<0.5f)out.append(perf.fx_page()==2?"Self":"Master");else{out.append("Track");out.number(raw,0);}}
   else if(perf.mode()==UiMode::Generate && perf.generate_page()==4 && i==0){const char* modes[]={"Off","Up","Down","Up/down","Random"};out.append(modes[unsigned(raw)%5]);}
   else if(perf.mode()==UiMode::Generate && perf.generate_page()==4 && i==1){out.number(float(1u<<unsigned(raw)),0);out.append("x");}
   else if(perf.mode()==UiMode::Generate && perf.generate_page()==1 && i==3){const char* modes[]={"Wrap","Bounce","Clamp"};out.append(modes[unsigned(track_at(p,p.active_pattern,perf.selected_track()).accumulator.mode)]);}
   else if(perf.mode()==UiMode::Modulation && ((perf.modulation_page()==1 && i==5) || (perf.modulation_page()==2 && i==5))){static const char* names[]={"Replace","Add","Multiply"};out.append(names[unsigned(raw)]);}
   else if(perf.mode()==UiMode::Modulation && perf.modulation_page()==4 && i==5){out.append(raw>0?"RPN":"NRPN");}
   else if(perf.mode()==UiMode::Modulation && ((perf.modulation_page()==1 && i==6) || (perf.modulation_page()==2 && i>=6) || (perf.modulation_page()==3 && i==7 && !perf.shifted()))){out.append(raw>0?"On":"Off");}
   else if(perf.mode()==UiMode::Modulation && perf.modulation_page()==3 && (i==5 || i==6)){static const char* notes[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};out.append(i==5?notes[unsigned(raw)%12]:scale_name(unsigned(raw)));}
   else if(perf.mode()==UiMode::Settings){out.append(perf.setting_text(i));}

   else if(perf.source_select() && i==0){out.append(instrument_descriptor(perf.source_cursor())->family);}
   else if(perf.source_select() && i==1){out.append(instrument_descriptor(perf.source_cursor())->name);}
   else if(perf.library_catalog_controls() && i==2){const auto* engine=instrument_descriptor(unsigned(perf.browser().library_instrument));out.append(engine?engine->name:"UNAVAILABLE");}else if(perf.library_catalog_controls() && i==3){out.append(perf.browser().library_originals?"ORIGINALS":"MY VERSIONS");}
   else if(perf.mode()==UiMode::Effects && perf.fx_page()==5 && i==0){static const char* nodes[]={"TONE","INSERT 1","INSERT 2","COMP"};out.append(nodes[perf.chain_node()<4?perf.chain_node():0]);}

   else{out.number(displayed,precision);if(*unit)out.append(unit);}

  return out;
 }
}
