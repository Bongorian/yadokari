// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "layer_controls.h"
namespace groove {
auto UiRenderer::audio_input_name(unsigned source,char* out) -> const char*{unsigned t=capture_track(source);if(t<16){out[0]='T';out[1]=char('0'+(t+1)/10);out[2]=char('0'+(t+1)%10);out[3]=' ';copy_text(out+4,28,capture_name(source));return out;}if(source>=53){copy_text(out,32,"Group 0");out[6]=char('0'+source-52);return out;}return source==1?"Line In":capture_name(source);}
auto UiRenderer::pattern(const ProjectState& p,const Performance& perf) -> void{
  const auto t=track_at(p,p.active_pattern,perf.selected_track());uint32_t color=ui::track_color(p,perf.selected_track(),theme);
  bool overview=perf.mode()!=UiMode::Step || perf.step_overview();unsigned first=overview?(perf.page()/4)*64:perf.page()*16,count=overview?64:16;
  if(t.instrument==Instrument::DrumKit && perf.mode()==UiMode::Step && perf.select_held()){for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col){unsigned n=(3-row)*4+col,slot=t.kit.pads[n].sample[0]<kSampleAssets?t.kit.pads[n].sample[0]:t.kit.pads[n].sample[1];int x=10+int(col)*116,y=81+int(row)*27;relief(0,x,y,112,24,n==perf.selected_kit_pad()?theme.raised:theme.surface);value(0,x+4,y+2,24,n+1,theme.teal,Font::Small,0);scrolling_label(0,x+30,y+6,slot<kSampleAssets && p.assets[slot].path[0]?filename(p.assets[slot].path):"Empty",slot<kSampleAssets?theme.text:theme.disabled,Font::Small,78);}advice("SELECT + PAD: CHOOSE SOUND");return;}
  const bool kit=t.instrument==Instrument::DrumKit;
  const unsigned pad=perf.selected_kit_pad();
  const auto& clip=p.clips[perf.selected_track()];
  const bool running=perf.playing() && clip.playing && p.active_pattern==clip.pattern;
  for(unsigned n=0;n<count;++n){
   const unsigned i=first+n;
   const int x=overview?10+int(n%16)*29:10+int(n%8)*58;
   const int y=overview?81+int(n/16)*26:81+int(n/8)*54;
   const auto& step=t.steps[i];
   bool locked=false;
   for(const auto& lock:step.locks)locked|=lock.enabled;
   bool enabled=step.enabled;
   unsigned velocity=step.velocity;
   if(kit){
    const auto& s=t.kit.steps[pad][i];
    enabled=s.enabled;velocity=s.velocity;
    locked|=s.sample_lock<kSampleAssets || s.start_lock<255 || s.pitch_lock || s.reverse_lock<2 ||
            s.filter_lock<255 || s.level_lock<128 || s.delay_lock<128 || s.reverb_lock<128;
   }
   const bool lock_only=!kit && step.lock_only && !enabled;
   const bool selected=i==perf.selected_step();
   step_cell(0,x,y,overview?25:52,overview?22:47,i+1,enabled,running && i==perf.position(perf.selected_track()),
             selected,locked || lock_only,i<t.length,color,velocity);
   if(!overview){
    if(lock_only)centered_label(0,x+3,y+24,46,17,"LOCK",theme.mod);
    else if(enabled || selected)number_band(0,x+14,y+24,32,17,velocity,enabled && i<t.length?theme.text:theme.secondary,Font::Body,0);
    else if(i<t.length)fill(0,x+22,y+32,8,1,theme.border);
   }
   if(kit)continue;
   step_attributes(0,x+(overview?9:6),y+(overview?16:26),step.slide(),step.accent(),enabled && i<t.length,overview);
   unsigned extra=0;for(uint8_t note:step.chord)extra+=note<128;
   for(unsigned c=0;c<(overview && extra>2?2:extra);++c)
    fill(0,x+3+int(c)*4,y+(overview?17:41),overview?2:3,overview?2:3,enabled?theme.accent:theme.disabled);
  }
  if(kit){
   label_band(0,14,187,70,16,"KIT PAD",theme.secondary,Font::Small);
   number_band(0,84,187,34,16,pad+1,theme.teal,Font::Body,0);
   advice("SELECT + PAD: SOUND / TURN: STEP");
  }
  if(!kit)for(unsigned page=0;page<4;++page)rounded(0,10+int(page)*20,196,14,3,1,page==perf.page()%4?color:theme.border);
  if(perf.mode()!=UiMode::Keyboard || !perf.shifted()){label_band(0,kit?126:104,186,50,16,"Length",theme.secondary,Font::Small);number_band(0,kit?174:156,186,29,16,t.length,theme.text,Font::Body,0);label_band(0,213,186,89,16,"Selected step",theme.secondary,Font::Small);number_band(0,302,186,31,16,perf.selected_step()+1,theme.text,Font::Body,0);}
  if(perf.mode()==UiMode::Keyboard && perf.shifted()){advice("SHIFT + PADS: EDIT CHORD");}else if(perf.mode()==UiMode::Step){if(perf.note_recording() && p.ui.note_replace && track_at(p,p.clips[perf.note_record_track()].pattern,perf.note_record_track()).instrument!=Instrument::DrumKit){label_band(0,363,186,76,16,"REC TRACK",theme.red,Font::Small);number_band(0,439,186,31,16,perf.note_record_track()+1,theme.red,Font::Body,0);}else label(0,363,189,overview?"64-step view":"Velocity / 16",theme.secondary,Font::Small,107);}
 }
auto UiRenderer::pads(const ProjectState& p,const Performance& perf) -> void{
  const auto selected=track_at(p,p.active_pattern,perf.selected_track());bool kit=perf.pad_role()==ui::PadRole::Kit || perf.pad_role()==ui::PadRole::KitSelect || perf.pad_role()==ui::PadRole::KitMute || perf.pad_role()==ui::PadRole::KitSolo;
  if(perf.mode()==UiMode::Keyboard){note_grid(p,perf,false);return;}
  for(unsigned n=0;n<16;++n){
   const int x=10+int(n%4)*117,y=81+int(mk3::pad_logical(n)/4)*30;
   const auto t=track_at(p,p.clips[n].pattern,n);
   const bool active=kit?n==perf.selected_kit_pad():n==perf.selected_track();
   const auto kind=ui::track_engine_kind(p,kit?perf.selected_track():n);
   const auto& pad=selected.kit.pads[n];
   const unsigned slot=kit?(pad.sample[0]<kSampleAssets?pad.sample[0]:pad.sample[1]):t.sample_slot;
   const char* name=kit?(slot<kSampleAssets && p.assets[slot].path[0]?filename(p.assets[slot].path):"EMPTY"):track_display_name(t,p.audio[n].kind);
   const bool empty=kind==ui::EngineKind::Empty && !__builtin_strcmp(name,"EMPTY");
   const bool muted=kit?pad.muted:perf.audible_muted(n);
   const auto ink=ui::engine_kind_color(kind,theme);
   fill(0,x,y,109,26,active?theme.raised:empty?ui::mix(theme.background,theme.surface,140):theme.surface);
   if(active)selected_mark(0,x,y,109,26);
   if(!empty)fill(0,x,y+1,3,22,active?theme.accent:ink);
   if(active)fill(0,x+5,y+1,27,11,theme.accent);
   number_band(0,x+5,y+1,24,11,n+1,active?theme.background:theme.secondary,Font::Small,0);
   if(muted)centered_label(0,x+35,y+1,69,12,"MUTED",theme.warn);
   else if(!empty)kind_chip(0,x+35,y+1,69,kind);
   if(empty && !muted)centered_label(0,x+35,y+1,69,12,"EMPTY",ink);
   else aligned_band(0,x+7,y+13,98,11,name,muted?theme.disabled:theme.text,Font::Small,ui::TextAlign::Left,ui::TextKind::Cell,false,true);
  }
 }
auto UiRenderer::kit_panel(const ProjectState& p,const Performance& perf) -> void{
  const auto t=track_at(p,p.active_pattern,perf.selected_track());unsigned index=perf.selected_kit_pad();const auto& pad=t.kit.pads[index];const auto& step=t.kit.steps[index][perf.selected_step()];
  panel(1,10,79,460,128);label(1,24,86,"DRUM KIT / PAD",theme.secondary,Font::Small,180);value(1,215,77,55,index+1,theme.teal,Font::Number,0);badge(1,320,83,125,pad.muted?"MUTED":"READY",pad.muted?theme.red:theme.teal);
  const char* name=pad.sample[0]<kSampleAssets && p.assets[pad.sample[0]].path[0]?filename(p.assets[pad.sample[0]].path):"No sample";
  scrolling_label(1,24,121,name,theme.text,Font::Body,420);label_band(1,24,140,58,16,"Level",theme.secondary,Font::Small);number_band(1,83,140,72,16,pad.level*100,theme.text,Font::Body,0);label_band(1,169,140,44,16,"Pan",theme.secondary,Font::Small);number_band(1,213,140,63,16,pad.pan*100,theme.text,Font::Body,0);label_band(1,292,140,60,16,"Choke",theme.secondary,Font::Small);number_band(1,357,140,45,16,pad.edit.choke,theme.text,Font::Body,0);
  label_band(1,24,164,45,16,"Step",theme.secondary,Font::Small);number_band(1,70,164,45,16,perf.selected_step()+1,theme.teal,Font::Body,0);label(1,136,167,"Sample lock",theme.secondary,Font::Small,96);if(step.sample_lock<kSampleAssets)value(1,238,161,49,step.sample_lock+1,theme.amber,Font::Body,0);else label(1,238,167,"OFF",theme.secondary,Font::Small,49);label_band(1,309,164,63,16,"Ratchet",theme.secondary,Font::Small);number_band(1,378,164,45,16,step.ratchet,theme.text,Font::Body,0);
  advice("PAD: PLAY / SELECT   STEP: PROGRAM   MUTE: PAD");
 }
auto UiRenderer::library_catalog(const ProjectState& p,const Performance& perf) -> void{
 const auto& b=perf.browser();unsigned first=b.cursor/6*6;
 for(unsigned i=first;i<b.count && i<first+6;++i){int y=81+int(i-first)*20;bool selected=i==b.cursor;
  list_row(0,10,y,460,19,{"","","",selected,true,0});
  scrolling_label(0,20,y+4,filename(b.entries[i].name),selected?theme.text:theme.secondary,Font::Small,275);
  kind_chip(0,306,y+2,74,ui::engine_kind(b.library_engine[i]));label(0,390,y+4,b.library_factory[i]?"FACTORY":"USER",theme.secondary,Font::Small,70);
 }
 if(!b.count)empty_state(0,20,90,440,b.library_kits?"NO KITS":"NO SOUNDS FOR THIS ENGINE","CHANGE KIND, ENGINE OR ORIGIN / FILES");
 scrolling_label(1,20,86,track_display_name(p.tracks[perf.selected_track()],p.audio[perf.selected_track()].kind),theme.secondary,Font::Small,440);
 if(b.cursor<b.count){scrolling_label(1,20,125,b.entries[b.cursor].name,theme.text,Font::Body,440);label(1,20,160,b.library_factory[b.cursor]?"FACTORY":"USER",theme.secondary,Font::Small,150);label(1,350,139,"TRACK",theme.secondary,Font::Small,100);value(1,351,153,100,perf.selected_track()+1,theme.teal,Font::Body,0);label_band(1,180,157,50,16,"REV",theme.secondary,Font::Small);number_band(1,230,157,100,16,b.library_revision[b.cursor],theme.text,Font::Small,0);if(b.previewing)badge(1,20,183,150,"PREVIEW",theme.teal);}
 advice(ui::FileToast::instruction(b.status)?b.status:"");
}
auto UiRenderer::browser(const ProjectState& p,const Performance& perf) -> void{const auto& b=perf.browser();if(b.new_project_list){panel(0,10,79,460,128);panel(1,10,79,460,128);label(0,24,85,"NEW PROJECT / EMPTY + TEMPLATES",theme.secondary,Font::Small,430);unsigned first=b.cursor/4*4;for(unsigned i=0;i<4 && first+i<b.count;++i){unsigned row=first+i;int y=111+int(i)*22;if(row==b.cursor)fill(0,20,y-2,438,21,theme.raised);label(0,26,y,b.entries[row].name,row==b.cursor?theme.text:theme.secondary,Font::Body,425);}label(1,24,85,b.folder_offset+b.cursor?"TEMPLATE > UNTITLED":"EMPTY PROJECT",theme.text,Font::Heading,430);label(1,24,126,"FIRST SAVE: SAVE AS",theme.secondary,Font::Body,430);label(1,24,158,"FACTORY SOURCE IS KEPT",theme.secondary,Font::Body,430);label(1,24,185,"TOP 1 OPEN / TOP 2 CANCEL",theme.secondary,Font::Small,430);return;}if(perf.browser_editing()){const auto& e=b.edit;const char* title=e.operation==BrowserOperation::RenameTrack?"RENAME TRACK":e.operation==BrowserOperation::SavePreset?(e.duplicate?"DUPLICATE PRESET":"SAVE PRESET AS"):e.operation==BrowserOperation::OverwritePreset?"OVERWRITE PRESET":e.operation==BrowserOperation::SaveProject?"SAVE PROJECT AS":e.operation==BrowserOperation::Delete?"DELETE":e.operation==BrowserOperation::Rename?"RENAME":"NEW FOLDER";panel(0,10,79,460,128);panel(1,10,79,460,128);if(perf.preset_fx_editing()){label(0,24,174,"KNOB 3 / INCLUDE FX",theme.secondary,Font::Small,300);badge(0,350,169,100,e.include_fx?"ON":"OFF",e.include_fx?theme.teal:theme.dim);label(0,24,192,e.duplicate?"KNOB 4 / NEW GUID":"KNOB 4 / SAME LINEAGE",theme.secondary,Font::Small,420);}label(0,24,88,title,theme.text,Font::Body,420);label(0,24,119,e.source[0]?filename(e.source):b.directory,theme.secondary,Font::Body,420);advice("APPLY: TOP 1   CANCEL: TOP 2");advice(ui::FileToast::instruction(b.status)?b.status:"");if(e.operation==BrowserOperation::OverwritePreset){label(1,24,88,"Replace this saved preset?",theme.warn,Font::Body,420);label(1,24,126,e.name,theme.text,Font::Body,420);advice("TOP 1: OVERWRITE   TOP 2: CANCEL");}else if(e.operation==BrowserOperation::Delete){label(1,24,88,"Permanently remove this entry?",theme.warn,Font::Body,420);label(1,24,126,"Referenced or uncertain files are kept",theme.secondary,Font::Small,420);}else{char shown[25]{},prefix[25]{};unsigned first=(e.cursor/24)*24,i=0;while(i<24 && e.name[first+i]){shown[i]=e.name[first+i];if(i<e.cursor-first)prefix[i]=shown[i];++i;}label(1,24,88,"NAME",theme.secondary,Font::Small,420);label(1,24,118,shown,theme.text,Font::Body,420);label(1,24+ui::text_width(prefix,Font::Body,false),140,"^",theme.teal,Font::Small,20);advice("TURN: CHARACTER   KNOB 1: CURSOR");advice("TOP 5: INSERT   TOP 6: ERASE");}return;}const auto& meta=perf.preview_metadata();bool favorite=b.preview_path[0]?perf.sample_favorite(b.preview_path):meta.favorite;label(0,14,80,b.directory[0]?b.directory:"DATA / root",theme.secondary,Font::Small,330);if(b.favorites_only)badge(0,360,78,110,"FAVORITES",theme.teal);if(!b.count)empty_state(0,24,115,430,"No entries",b.favorites_only?"No favorites in this folder":"Open a folder or add content");unsigned first=(b.cursor/4)*4;for(unsigned i=0;i<4 && first+i<b.count;++i){unsigned index=first+i;const auto& e=b.entries[index];int y=98+int(i)*22;bool selected=index==b.cursor;list_row(0,10,y,460,20,{e.name,"",e.directory?"DIR":e.unsupported?"UNSUPPORTED":is_recording_part(e.name)?"PART":is_soundfont_file(e.name)?"SF2":is_dx7_file(e.name)?"DX7":is_midi_file(e.name)?"MIDI":is_ipa_file(e.name)?"IPA":is_groove_file(e.name)?"GROOVE":e.content_kind==1?"SONG":e.content_kind==2?"KIT":e.content_kind==3?"PATCH":browser_project_kind(e.name)?"MGX":"WAV",selected,true,0});}
  label_band(0,14,187,345,16,b.status,b.missing?theme.red:theme.secondary,Font::Small);
  const unsigned loaded=b.folder_offset+b.count;
  KnobValue position;
  position.number(b.cursor<b.count?b.folder_offset+b.cursor+1:0,0);
  position.append("/");position.number(b.folder_total>loaded?b.folder_total:loaded,0);
  aligned_band(0,360,187,110,16,position.text,theme.secondary,Font::Small,ui::TextAlign::Right);
  panel(1,10,79,460,128);bool sf2=b.cursor<b.count && !b.entries[b.cursor].directory && is_soundfont_file(b.entries[b.cursor].name);bool dx7=b.cursor<b.count && !b.entries[b.cursor].directory && is_dx7_file(b.entries[b.cursor].name);bool midi=b.cursor<b.count && !b.entries[b.cursor].directory && is_midi_file(b.entries[b.cursor].name);scrolling_label(1,23,85,(midi||dx7||sf2||!b.preview.frames) && b.cursor<b.count?b.entries[b.cursor].name:b.preview.frames && *b.preview_path?filename(b.preview_path):"Select a file",theme.text,Font::Body,midi||!b.preview.frames?434:280);if(sf2){label(1,23,120,"SOUNDFONT BANK",theme.text,Font::Body,420);label(1,23,148,"OPEN: ASSIGN TO TRACK",theme.text,Font::Body,420);label(1,23,176,"SYNTH: BANK / PROGRAM",theme.secondary,Font::Small,420);}else if(dx7){label(1,23,120,"DX7 / 32 VOICES",theme.text,Font::Body,420);label(1,23,148,"OPEN: IMPORT PRESET FILES",theme.text,Font::Body,420);label(1,23,176,"Bank kept / pool unchanged",theme.secondary,Font::Small,420);}else if(midi){label_band(1,24,117,180,16,"Source channel",theme.secondary,Font::Body);number_band(1,210,117,55,16,track_at(p,p.active_pattern,perf.selected_track()).midi_channel+1,theme.teal,Font::Number,0);advice(perf.midi_import_confirmation()?(perf.modal_progress()?"IMPORTING   LEFT: CANCEL":perf.midi_loss_decision()?"PUSH: KEEP LAST HIT   LEFT: CANCEL":"PUSH: IMPORT   LEFT: CANCEL"):"SHIFT + IMPORT: REVIEW STEPS");label(1,24,180,track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::ExternalMidi?"RPN / NRPN may transmit on import":"Select MIDI OUT for RPN / NRPN",theme.amber,Font::Small,420);}else if(b.preview.frames){{SampleEdit whole{};sample_wave(1,24,115,420,44,perf,whole,perf.visual().preview_active && perf.previewing_displayed() && perf.preview_frame_current(),perf.visual().preview_position,0,1,false);if(b.previewing && perf.previewing_displayed()){auto pcm=ui::pcm_visual(perf,VisualSource::CapturePcm);visual_scope(1,24,160,420,12,pcm,theme.mod);}}
   char root[12];pitch_name(meta.root,root);
   number_band(1,24,178,73,18,float(b.preview.frames)/b.preview.rate,theme.text,Font::Body,2);
   label_band(1,101,178,16,18,"s",theme.secondary);
   number_band(1,120,178,48,18,b.preview.rate/1000.0f,theme.text,Font::Body,1);
   label_band(1,172,178,30,18,"kHz",theme.secondary);
   label_band(1,218,178,34,18,"Root",theme.secondary);
   label_band(1,260,178,48,18,root,theme.text,Font::Body);
   label_band(1,327,178,34,18,"BPM",theme.secondary);
   if(meta.bpm)number_band(1,363,178,45,18,meta.bpm,theme.text,Font::Body,0);
   else label_band(1,374,178,30,18,"--",theme.secondary,Font::Body);
   badge(1,320,84,131,b.analysis_pending && b.analysis_pending_source==(b.preview.reader?static_cast<const void*>(b.preview.reader):static_cast<const void*>(b.preview.data))?"ANALYZING":b.previewing?(perf.previewing_displayed()?"PREVIEW / CUE":"OTHER / CUE"):favorite?"FAVORITE":"Ready",b.analysis_pending && b.analysis_pending_source==(b.preview.reader?static_cast<const void*>(b.preview.reader):static_cast<const void*>(b.preview.data))?theme.amber:b.previewing?(perf.previewing_displayed()?theme.blue:theme.amber):favorite?theme.amber:theme.secondary);}
  (void)p;
 }
auto UiRenderer::diagnostics(const Performance& perf) -> void{
  const auto& d=perf.diagnostics();
  static const char* midi_status_text[]={"UNKNOWN","NO CONTROLLER","NO INTERFACE","OTHER CONTROLLER","READY","OUTPUT BLOCKED","BINDING LIMIT"};
  section(0,24,77,430,"USB");key_value(0,24,99,430,"LINK",d.connected?"CONNECTED":"DISCONNECTED");
  char text[40];format_value(text,d.endpoint_count,0);key_value(0,24,118,200,"ENDPOINTS",text);format_value(text,d.transfer_errors,0);key_value(0,252,118,200,"ERRORS",text);
  section(0,24,139,430,"HID");format_value(text,d.reports,0);key_value(0,24,160,200,"REPORTS",text);
  for(unsigned i=0;i<6 && i<d.last_hid_size;++i)value(0,252+int(i)*33,160,30,d.last_hid[i],theme.secondary,Font::Small,0);
  section(0,24,181,430,"AUDIO");label(0,24,203,d.audio_drain_stalled?"DRAIN STALLED":d.audio_active?"USB AUDIO ACTIVE":"USB AUDIO UNAVAILABLE",d.audio_drain_stalled?theme.danger:theme.secondary,Font::Small,260);
  format_value(text,d.tx_channels,0);key_value(0,24,221,200,"TX CH",text);format_value(text,d.rx_channels,0);key_value(0,252,221,200,"RX CH",text);
  section(1,24,77,430,"MIDI");format_value(text,d.midi_in,0);key_value(1,24,99,200,"IN",text);format_value(text,d.midi_out,0);key_value(1,252,99,200,"OUT",text);
  format_value(text,d.midi_dropped,0);key_value(1,24,118,200,"DROPPED",text);label(1,252,118,midi_status_text[unsigned(d.midi_status)],d.midi_status==MidiDiagnosticStatus::Ready?theme.teal:theme.secondary,Font::Small,200);
  section(1,24,139,430,"LOG");unsigned offset=perf.diagnostic_offset()<d.log_count?perf.diagnostic_offset():0;
  for(unsigned i=0;i<3 && i+offset<d.log_count;++i){const auto& e=d.log[(d.log_cursor+15-i-offset)%16];int y=162+int(i)*23;label(1,24,y,e.kind==DiagnosticKind::TransferError?"TRANSFER ERROR":e.kind==DiagnosticKind::Hid?"HID":e.kind==DiagnosticKind::MidiIn?"MIDI IN":"MIDI OUT",e.kind==DiagnosticKind::TransferError?theme.danger:theme.secondary,Font::Small,170);value(1,204,y,170,float(e.timestamp/1000),theme.text,Font::Small,0);label(1,390,y,"ms",theme.secondary,Font::Small,40);}
  advice("TURN: LOG SCROLL / EVENTS: UNDO");
 }
auto UiRenderer::mutation(const ProjectState& p,const Performance& perf) -> void{const auto t=track_at(p,p.active_pattern,perf.selected_track());panel(0,10,79,460,128);label(0,24,85,"Original / live mutation",theme.secondary,Font::Small,320);label(0,360,85,"Page",theme.secondary,Font::Small,40);value(0,409,81,35,perf.page()+1,theme.text,Font::Body,0);for(unsigned i=0;i<16;++i){unsigned cell=perf.page()*16+i;auto step=mutation_step(t,cell);int x=24+int(i)*27;relief(0,x,111,22,26,cell>=t.length?theme.border:t.steps[cell].enabled?theme.blue:theme.raised);relief(0,x,146,22,26,cell>=t.length?theme.border:step.enabled?theme.teal:theme.raised);}label(0,24,183,"Blue: source    Teal: transformed",theme.secondary,Font::Small,420);panel(1,10,79,460,128);label(1,24,85,t.mutation.frozen?"Frozen mutation target":"Seeded pattern mutation",t.mutation.frozen?theme.amber:theme.secondary,Font::Small,400);value(1,24,108,110,t.mutation.amount,theme.text,Font::Number,0);label(1,138,126,"%",theme.secondary,Font::Small,25);progress(1,24,156,430,6,float(t.mutation.amount)/100,theme.teal);advice("Strip: amount   Shift + Generate: Freeze");}
auto UiRenderer::module_picture(const ProjectState& p,const Performance& perf) -> void{
  for(unsigned side=0;side<2;++side){label(side,24,81,"MIDI CHANNEL > TRACK / PRESET",theme.secondary,Font::Small,430);for(unsigned row=0;row<8;++row){unsigned t=side*8+row;int y=101+int(row)*11;auto color=t==perf.selected_track()?theme.teal:theme.secondary;value(side,24,y,24,float(t+1),color,Font::Small,0);line(side,55,y+5,85,y+5,color,1);value(side,93,y,24,float(t+1),color,Font::Small,0);const auto& track=p.tracks[t];scrolling_label(side,128,y,p.audio[t].kind!=TrackKind::Instrument?"AUDIO / MIDI DISABLED":track_display_name(track,p.audio[t].kind),color,Font::Small,290);progress(side,426,y+4,27,3,perf.visual().peak[t],theme.teal);}}
  label(0,24,194,"BANK: CC0=0 / CC32=0 OR 1   PC=1-128",theme.secondary,Font::Small,430);
  static const char* status[]={"SEQUENCER STOPPED / TOP 5: EXIT MODULE","BANK OUT OF RANGE / SOUND KEPT","EMPTY POOL SLOT / SOUND KEPT","UNKNOWN ENGINE / SOUND KEPT","UNAVAILABLE OR BUSY / SOUND KEPT","AUDIO TRACK / SOUND KEPT"};unsigned reason=perf.visual().module_reason[perf.selected_track()];label(1,24,194,status[reason<6?reason:4],reason?theme.warn:theme.secondary,Font::Small,430);
 }
auto UiRenderer::project(const ProjectState& p,const Performance& perf) -> void{
  if(perf.browser_editing()){browser(p,perf);return;}

  const char* names[]={"PROJECT FILES","STORE POOL","RECALL POOL"};
  for(unsigned i=0;i<3;++i)list_row(0,16,91+int(i)*29,448,26,{names[i],"","",perf.project_list_cursor()==i,true,0});
  advice("TURN: ACTION / PUSH: APPLY / K4: POOL SLOT");
  scrolling_label(1,24,85,perf.bake_collect_path()?filename(perf.bake_collect_path()):perf.project_name(),theme.text,Font::Body,430);if(perf.bake_collect_path())advice("TOP 5: COLLECT PRESET + SAMPLE");
  if(perf.project_list_cursor()){
   const auto& sound=p.sounds[perf.sound_slot()];
   const char* name=sound.preset_name[0]?sound.preset_name:instrument_descriptor(unsigned(sound.instrument))->name;
   if(sound.mod_routes.count){
    scrolling_label(1,24,107,name,theme.text,Font::Body,254);
    KnobValue slot;slot.append("POOL SLOT");slot.number(perf.sound_slot()+1,0);
    aligned_band(1,286,107,168,16,slot.text,theme.secondary,Font::Small,ui::TextAlign::Right);
    KnobValue heading;heading.append("SOUND MOD ROUTES");heading.number(sound.mod_routes.count,0);
    label(1,24,127,heading.text,theme.secondary,Font::Small,430);
    for(unsigned i=0;i<sound.mod_routes.count;++i){
     const auto& route=sound.mod_routes.rows[i];const int y=144+int(i)*15;
     label(1,24,y,mod_source_name(route.source),theme.secondary,Font::Small,112);
     const auto* target=target_descriptor(route.parameter);
     label(1,150,y,target?target->name:"?",theme.text,Font::Small,304);
    }
   }else{
    scrolling_label(1,24,116,name,theme.secondary,Font::Heading,430);
    label_band(1,24,151,150,16,"POOL SLOT",theme.secondary,Font::Small);number_band(1,190,151,80,16,perf.sound_slot()+1,theme.text,Font::Body,0);
   }
  }
  else {
   unsigned selected=perf.asset_cursor(),start=selected>1?selected-1:0;
   if(start>61)start=61;
   for(unsigned i=0;i<3;++i){
    unsigned n=start+i;int y=109+int(i)*23;
    if(n==selected)fill(1,20,y-2,438,20,theme.raised);
    value(1,24,y,28,n+1,n==selected?theme.accent:theme.secondary,Font::Small,0);
    scrolling_label(1,67,y,p.assets[n].path[0]?p.assets[n].path:"Empty asset",p.assets[n].path[0]?theme.text:theme.dim,Font::Body,385);
   }
   for(unsigned n=0;n<kSampleAssets;++n){
    int x=24+int(n)*6+int(n/16)*7;
    fill(1,x,190,5,6,p.assets[n].path[0]?theme.secondary:theme.raised);
    if(n==selected)fill(1,x,198,5,2,theme.accent);
   }
  }
 }
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto UiRenderer::settings(const Performance& perf) -> void{
  static const char* headings[]={"APPEARANCE","LCD OUTPUT","PAD / STRIP LIGHTS","PAD RESPONSE","AUDIO INPUT / TUNER","MIDI CONTROL","DATA / SYSTEM"};unsigned page=perf.settings_page();
  label(0,24,82,headings[page],theme.secondary,Font::Small,420);
  for(unsigned i=0;i<perf.settings_count();++i){unsigned id=perf.setting_control(i);value_row(0,24,(perf.settings_count()>3?102+int(i)*24:105+int(i)*27),430,perf.settings_count()>3?22:25,{perf.setting_name(i),perf.setting_text(i),perf.setting_row_normalized(i),ui::settings_value_shape(id),id==6?3u:0u,true,i==perf.settings_cursor()});}
  advice(perf.device_saved()?"TURN: SELECT ITEM / K1: VALUE":"DEVICE SETTINGS NOT YET SAVED");
  if(page==0){relief(1,14,79,448,107,theme.surface);label(1,24,85,ui::Theme::name(perf.visual_settings().theme),theme.text,Font::Heading,430);label(1,24,119,"Aa 0123456789",theme.text,Font::Number,420);uint32_t colors[]={theme.teal,theme.amber,theme.red,theme.blue,theme.text,theme.secondary};for(unsigned i=0;i<6;++i)rounded(1,24+int(i)*72,161,60,7,3,colors[i]);label(1,24,191,"Shared type, color and motion on every page",theme.secondary,Font::Small,430);}
  else if(page==1 && perf.setting_control(perf.settings_cursor())==1){
   label(1,24,82,"THEME / K1",theme.text,Font::Small,176);
   label(1,205,82,"SCREEN + PAD FOCUS",theme.secondary,Font::Small,244);
   for(unsigned i=0;i<ui::Theme::kCount;++i){
    const int x=22+int(i)*88;
    const auto& swatch=ui::Theme::by_index(i);
    const bool current=i==perf.visual_settings().theme;
    fill(1,x,105,82,61,swatch.raised);
    fill(1,x+8,112,66,14,swatch.accent);
    centered_label(1,x,129,82,25,ui::Theme::name(i),swatch.text,Font::Small);
    if(current)selected_mark(1,x,105,82,61);
   }
   const char* labels[]={"PLAY","WAIT","REC"};
   const uint32_t colors[]={theme.motion,theme.warn,theme.danger};
   for(unsigned i=0;i<3;++i){
    const int x=26+int(i)*148;
    fill(1,x,184,12,10,colors[i]);
    label(1,x+20,181,labels[i],theme.text,Font::Small,108);
   }
  }
  else if(page==1){label(1,24,85,"Software screen level",theme.text,Font::Heading,430);uint32_t colors[]={0xffff0000,0xff00ff00,0xff0000ff};for(unsigned i=0;i<3;++i){rounded(1,24+int(i)*144,124,128,32,0,colors[i]);label(1,24+int(i)*144,164,i==0?"RED":i==1?"GREEN":"BLUE",theme.secondary,Font::Small,128);}label(1,24,191,"Pixel intensity / does not change LCD backlight",theme.secondary,Font::Small,430);}

  else if(page==2){
   label(1,24,82,"PAD LED PREVIEW",theme.text,Font::Small,430);
   using S=ui::LedState;const S states[]={S::Muted,S::Assigned,S::Selected,S::Playing,S::Queued,S::Recording};const char* names[]={"MUTED","ASSIGNED","SELECTED","PLAY","QUEUED","DANGER / REC"};
   for(unsigned i=0;i<6;++i){int x=24+int(i%3)*148,y=102+int(i/3)*18;fill(1,x,y,10,10,ui::PadPalette::rgb(states[i],theme,{perf.selected_engine_kind()},0,ui::Motion::Off));label(1,x+15,y,names[i],theme.secondary,Font::Small,130);}
   label(1,24,140,"TRACK TYPE",theme.secondary,Font::Small,430);
   for(unsigned i=0;i<7;++i)kind_chip(1,24+int(i%4)*110,158+int(i/4)*18,94,ui::EngineKind(i));
   label(1,24,197,"LED LEVELS   LOW  /  MEDIUM  /  HIGH",theme.secondary,Font::Small,430);
   ui::LedFrame leds;perf.led_frame(leds);for(unsigned i=0;i<16;++i)fill(0,24+int(i)*26,170,20,6,leds.pad_rgb[mk3::pad_logical(i)]);
  }

  else if(page==3){
   label(1,24,85,perf.velocity_fixed()?"FIXED VEL 127":"Strike pressure > velocity",theme.text,Font::Heading,430);
   graph_grid(1,40,112,390,67);
   for(unsigned n=1;n<=64;++n)
    line(1,40+(n-1)*390.f/64,179-perf.strike_velocity((n-1)*4095/64)*67.f/127,
         40+n*390.f/64,179-perf.strike_velocity(n*4095/64)*67.f/127,theme.accent,2);
   if(perf.test_pad()<16){
    const unsigned raw=perf.test_strike(),velocity=perf.strike_velocity(raw);
    fill(1,37+int(raw*390/4095),176-int(velocity*67/127),7,7,theme.warn);
    KnobValue info;
    info.append("PAD");info.number(perf.test_pad()+1,0);
    info.append("RAW");info.number(raw,0);info.append("VEL");info.number(velocity,0);
    info.append("PRESS");info.number(perf.test_pressure(),0);
    label(1,24,191,info.text,theme.text,Font::Small,430);
   }else label(1,24,191,"Test pads 9-16 / silent",theme.secondary,Font::Small,430);
  }
  else if(page==4){label(0,24,165,"L",theme.secondary,Font::Small,16);level_meter(0,50,166,174,5,meter_amount(perf.visual().input_lr[0]),theme.teal);label(0,246,165,"R",theme.secondary,Font::Small,16);level_meter(0,270,166,174,5,meter_amount(perf.visual().input_lr[1]),theme.teal);const auto& t=perf.tuner();label(1,24,85,"TUNER / A4 = 440 Hz",theme.secondary,Font::Small,420);if(t.note<0)label(1,24,118,"Play a steady single note",theme.text,Font::Heading,420);else{static const char* pitches[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};char note[8];copy_text(note,sizeof note,pitches[t.note%12]);unsigned n=unsigned(__builtin_strlen(note));note[n++]=char('0'+t.note/12-1);note[n]=0;label(1,24,112,note,theme.text,Font::Number,90);value(1,145,115,100,t.hz,theme.text,Font::Body,1);label_band(1,252,115,25,16,"Hz",theme.secondary,Font::Small);number_band(1,295,115,88,16,t.cents,fabsf(t.cents)<5?theme.teal:theme.amber,Font::Body,1);label(1,390,118,"ct",theme.secondary,Font::Small,28);}line(1,40,161,440,161,theme.border);for(int ct=-50;ct<=50;ct+=25){int x=240+ct*4;line(1,x,155,x,167,ct?theme.secondary:theme.accent);}if(t.note>=0){float x=240+t.cents*4;line(1,x,149,x,173,theme.accent,2);}label(1,26,174,"-50",theme.secondary,Font::Small,38);label(1,235,174,"0",theme.secondary,Font::Small,20);label(1,421,174,"+50",theme.secondary,Font::Small,38);label(1,24,191,"Digital gain / tuner does not enable monitoring",theme.secondary,Font::Small,430);}
  else if(page==5){label(1,24,85,perf.device_settings().local?"PADS > INTERNAL SOUND":"PADS > MIDI OUT",theme.text,Font::Heading,430);label(1,24,122,"MIDI IN > TRACKS / always received",theme.secondary,Font::Body,430);label(1,24,150,perf.multitimbral()?"Module: Ch1-16 > Track1-16":"Normal: configured input routes",theme.accent,Font::Body,430);label(1,24,170,"NETWORK MIDI",theme.secondary,Font::Small,150);scrolling_label(1,24,186,perf.device_settings().network_midi?(perf.network_midi_status()[0]?perf.network_midi_status():"Starting"):"Off",perf.device_settings().network_midi?theme.text:theme.dim,Font::Body,430);advice("Top6: routes / Module exit stays stopped");}
  else{label(1,24,85,"DATA FREE",theme.text,Font::Heading,430);if(perf.storage_valid()){value(1,24,119,280,float(double(perf.storage_free())/(perf.system_space_unit()?1048576.:1073741824.)),theme.text,Font::Number,2);label(1,330,132,perf.system_space_unit()?"MiB":"GiB",theme.secondary,Font::Body,110);progress(1,24,165,420,10,perf.storage_total()?float(double(perf.storage_free())/perf.storage_total()):0,theme.accent);}else label(1,24,119,"Unavailable",theme.warn,Font::Body,420);label(1,24,191,"No format / no automatic media erase",theme.secondary,Font::Small,430);advice("Top7: diagnostics / Top8: update");}

 }
auto UiRenderer::gesture_page(const ProjectState& p,const Performance& perf) -> void{
  panel(0,10,79,460,128);label(0,24,85,"Gesture / one-bar loop",theme.secondary,Font::Body,400);for(unsigned n=0;n<8;++n)line(0,24,110+n*10,453,110+n*10,theme.border,1,100);for(unsigned i=0;i<p.gesture.count;++i){const auto& e=p.gesture.points[i];int x=24+int(float(e.tick)/p.gesture.ticks*429),y=110+(e.target==GestureTarget::Morph?7:e.target==GestureTarget::Macro?e.parameter%8:e.parameter%7)*10;rounded(0,x,y,3,6,1,e.target==GestureTarget::Morph?theme.amber:theme.teal);}if(perf.gesture_recording() || perf.gesture_playing())line(0,24+perf.visual().gesture_phase*429,108,24+perf.visual().gesture_phase*429,184,theme.amber,1.5f);label(0,24,190,perf.gesture_recording()?"Recording knobs + Strip":perf.gesture_playing()?"Playing / non-destructive layer":"REC starts a new gesture",perf.gesture_recording()?theme.red:theme.teal,Font::Body,420);
  panel(1,10,79,460,128);label(1,24,85,"Recorded movements",theme.secondary,Font::Body,250);value(1,24,108,109,p.gesture.count,theme.text,Font::Number,0);label(1,140,122,"/ 128 points",theme.secondary,Font::Body,190);label(1,24,154,"Record on any page / 96 PPQN",theme.text,Font::Body,430);advice("Shift + CLEAR confirms erase");
 }
auto UiRenderer::source_list(const ProjectState& p,const Performance& perf) -> void{
  panel(0,10,79,460,128);
  const auto t=track_at(p,p.active_pattern,perf.selected_track());
  label(0,24,85,"ENGINE",theme.secondary,Font::Small,200);
  if(t.instrument==Instrument::Unknown)label(0,200,85,"CURRENT: UNKNOWN ENGINE",theme.warn,Font::Small,250);
  static const char* families[]={"DRUM","SYNTH","SAMPLER","MACRO","FM","CREATIVE","MIDI","KIT","PHYSICAL"};
  struct Row{bool header;unsigned family;unsigned engine;};
  Row rows[40];unsigned count=0,cursor_row=0;
  for(unsigned f=0;f<9;++f){bool head=false;for(auto engine:kEngineDisplayOrder){const unsigned e=unsigned(engine);const char* want=families[f];const char* have=engine_family_name(engine);unsigned n=0;while(want[n] && want[n]==have[n])++n;if(want[n]!=have[n])continue;if(!head){rows[count]={true,f,e};++count;head=true;}if(e==perf.source_cursor())cursor_row=count;rows[count]={false,f,e};++count;}}
  unsigned start=cursor_row>3?cursor_row-3:0;if(start+8>count)start=count>8?count-8:0;
  for(unsigned i=0;i<8 && start+i<count;++i){const Row& r=rows[start+i];int y=100+int(i)*12;
   if(r.header){const auto family=engine_family_control(Instrument(r.engine));icon(0,22,y-1,family.icon,theme.secondary);label(0,42,y,families[r.family],theme.secondary,Font::Small,182);continue;}
   const auto* d=instrument_descriptor(r.engine);bool cursor=r.engine==perf.source_cursor();bool current=Instrument(r.engine)==t.instrument;
   if(cursor)rounded(0,18,y-1,424,11,3,theme.raised);
   if(current)rounded(0,25,y+2,5,5,2,theme.accent);
   scrolling_label(0,38,y,d->name,cursor || current?theme.text:theme.secondary,Font::Small,300);
   if(d->requires_48k)label(0,392,y,"48KHZ",theme.warn,Font::Small,60);
   else if(r.engine==unsigned(Instrument::Sampler))label(0,392,y,"ASSET",theme.secondary,Font::Small,60);
  }
 }
auto UiRenderer::source_detail(const ProjectState& p,const Performance& perf) -> void{
 const auto& b=perf.browser();const auto* d=instrument_descriptor(perf.source_cursor());if(!d)return;
 scrolling_label(1,20,82,d->name,theme.text,Font::Body,440);
 label(1,20,105,b.library_kits?"KITS / PUSH TO CHOOSE":"SOUNDS / PUSH TO CHOOSE",theme.secondary,Font::Small,440);
 if(!b.count){const auto action=perf.pending_file_action();const bool reading=action==FileAction::LibraryInspect || action==FileAction::LibraryRestore;empty_state(1,20,132,440,reading?"READING SOUNDS":"NO SOUNDS FOR THIS ENGINE",reading?"ENGINE LIST REMAINS AVAILABLE":"TOP 5: DEFAULT SOUND");return;}
 const unsigned first=b.cursor/4*4;
 for(unsigned i=first;i<b.count && i<first+4;++i){int y=128+int(i-first)*18;list_row(1,10,y,460,17,{"","","",i==b.cursor,true,0});scrolling_label(1,20,y+3,b.entries[i].name,i==b.cursor?theme.text:theme.secondary,Font::Small,340);label(1,390,y+3,b.library_factory[i]?"FACTORY":"USER",theme.secondary,Font::Small,70);}
 if(track_at(p,p.active_pattern,perf.selected_track()).instrument==Instrument::Unknown)advice("UNKNOWN PAYLOAD KEPT UNTIL LOAD IS CONFIRMED");
}
}
