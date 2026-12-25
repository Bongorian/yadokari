// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
namespace groove {
auto UiRenderer::note_grid(const ProjectState& p,const Performance& perf,bool chord) -> void{
  const auto t=track_at(p,p.active_pattern,perf.selected_track());ui::LedFrame leds;perf.led_frame(leds);
  char root[12];pitch_name(t.root_note,root);label(0,12,80,root,theme.text,Font::Small,55);scrolling_label(0,75,80,scale_name(scale_index(t.scale_mask)),theme.secondary,Font::Small,150);
  if(chord){label(0,235,80,chord_shape_definition(perf.chord_shape()).name,theme.text,Font::Small,110);static const char* inversions[]={"ROOT","INV 1","INV 2","INV 3"};label(0,354,80,inversions[perf.chord_inversion()],theme.teal,Font::Small,78);}else{value(0,253,76,37,perf.keyboard_octave(),theme.teal,Font::Body,0);if(perf.step_chord_editor()){label(0,319,80,"STEP",theme.secondary,Font::Small,44);value(0,368,76,55,perf.selected_step()+1,theme.teal,Font::Body,0);}}
  for(unsigned n=0;n<16;++n){unsigned hardware=(3-n/4)*4+n%4;int x=10+int(n%4)*117,y=98+int(3-n/4)*26;int input=perf.keyboard_note(n);uint8_t notes[kStepNotes]{};unsigned count=input<0?0:chord?chord_inputs(input,t,notes,perf.chord_shape(),perf.chord_inversion()):1;if(!chord && count)notes[0]=uint8_t(input);bool held=(perf.held_pad_mask()&(1u<<hardware))!=0;bool member=!chord && perf.step_chord_editor() && leds.pad_state[hardware]==ui::LedState::Selected;uint32_t color=leds.pad_rgb[hardware];relief(0,x,y,109,25,held || member?theme.raised:theme.surface);if(held || member)outline(0,x,y,109,25,ui::Geometry::cell,color);if(!count)continue;fill(0,x+4,y+22,101,2,color);
   if(!chord){char text[12];pitch_name(transform_note(notes[0],t),text);centered_label(0,x+4,y,101,16,text,held?theme.text:theme.secondary,Font::Body);
    unsigned pitch=transform_note(notes[0],t)%12;
    for(unsigned pc=0;pc<12;++pc)fill(0,x+8+int(pc)*8,y+17,6,2,pc==pitch?theme.text:theme.border);
    continue;
   }
   char name[24];pitch_name(unsigned(bounded(input+t.transpose,0,127)),name,false);const char* suffix=chord_shape_definition(perf.chord_shape()).suffix;if(!perf.chord_shape()){uint8_t base[4];unsigned c=chord_base(input,t,base);if(c==3){int third=transform_note(base[1],t)-transform_note(base[0],t),fifth=transform_note(base[2],t)-transform_note(base[0],t);suffix=third==4 && fifth==7?"":third==3 && fifth==7?"m":third==3 && fifth==6?"dim":third==4 && fifth==8?"aug":third==2 && fifth==7?"sus2":third==5 && fifth==7?"sus4":"scl";}}unsigned len=unsigned(__builtin_strlen(name));copy_text(name+len,sizeof name-len,suffix);label(0,x+5,y+1,name,theme.text,Font::Small,53);
   unsigned tones=0;
   for(unsigned k=0;k<count;++k){unsigned pitch=perf.chord_shape()?unsigned(bounded(notes[k]+t.transpose,0,127)):transform_note(notes[k],t);tones|=1u<<(pitch%12);}
   for(unsigned pc=0;pc<12;++pc)fill(0,x+59+int(pc)*4,y+6,3,3,tones&(1u<<pc)?color:theme.border);
   char pitches[64]{};unsigned at=0;for(unsigned i=0;i<count;++i){if(i)pitches[at++]=' ';char text[12];pitch_name(perf.chord_shape()?unsigned(bounded(notes[i]+t.transpose,0,127)):transform_note(notes[i],t),text);for(const char* c=text;*c && at<sizeof pitches-1;++c)pitches[at++]=*c;pitches[at]=0;}label(0,x+5,y+12,pitches,held?theme.text:theme.secondary,Font::Small,99);
  }
  if(!chord)advice(perf.step_chord_editor()?"PADS: STEP CHORD   TOP 6: RETURN":"PADS: PLAY   SHIFT + PAD: STEP CHORD");
 }
auto UiRenderer::step_chord_detail(const ProjectState& p,const Performance& perf) -> void{const auto t=track_at(p,p.active_pattern,perf.selected_track());const auto& step=t.steps[perf.selected_step()];uint8_t notes[kStepNotes];notes[0]=step.note;unsigned count=step.enabled?1:0;for(auto note:step.chord)if(note<128)notes[count++]=note;value(1,18,82,70,perf.selected_step()+1,theme.teal,Font::Number,0);for(unsigned i=0;i<count;++i){char text[12];int source=int(t.root_note)+int(notes[i])-60;pitch_name(step.chromatic?unsigned(bounded(source+t.transpose,0,127)):transform_note(source,t),text);label(1,112+int(i%4)*88,94+int(i/4)*44,text,theme.text,Font::Body,82);}if(!count)label(1,112,94,"EMPTY",theme.disabled,Font::Body,160);}
auto UiRenderer::scenes(const ProjectState& p,const Performance& perf) -> void{
  ui::LedFrame leds;perf.led_frame(leds);
  unsigned selected=perf.scene_slot();bool matches=perf.scene_matches_live(p.active_scene);
  if(perf.scene_panel()){
   const auto stored=p.scene_banks[selected].mask;
   const auto& live=perf.visual();
   label(0,16,79,"SCENE MORPH",theme.text,Font::Heading,164);
   value(0,185,78,35,selected+1,theme.teal,Font::Body,0);
   label(0,245,82,"PADS / SELECT TRACKS",theme.secondary,Font::Small,216);
   for(unsigned t=0;t<16;++t){
    const int x=12+int(t%4)*115,y=102+int(3-t/4)*26;
    const bool armed=perf.scene_mask()&(1u<<t);
    relief(0,x,y,109,23,armed?theme.raised:theme.surface);
    if(armed)selected_mark(0,x,y,109,23);
    value(0,x+9,y+1,26,t+1,armed?theme.accent:theme.secondary,Font::Body,0);
    if(stored&(1u<<t))label(0,x+43,y+4,"SAVED",theme.teal,Font::Small,64);
   }
   panel(1,10,79,460,128);
   label(1,24,88,perf.scene_auto()?"AUTO ON LAUNCH":"MANUAL",theme.text,Font::Heading,260);
   value(1,342,88,38,perf.scene_bars(),theme.teal,Font::Body,0);
   label(1,386,91,perf.scene_bars()==1?"BAR":"BARS",theme.secondary,Font::Small,65);
   const bool active=live.blend_scene<kScenes;
   label(1,24,120,active?(live.blend_running?"RUNNING / SCENE":"HOLD / SCENE"):(stored&perf.scene_mask())?"READY / TOUCH STRIP":stored?"SELECT A SAVED TRACK":"STORE TRACKS TO BEGIN",theme.secondary,Font::Small,238);
   if(active){
    value(1,266,117,40,live.blend_scene+1,theme.teal,Font::Body,0);
    value(1,365,117,56,int(live.blend_amount*100+.5f),theme.text,Font::Body,0);
    label(1,425,120,"%",theme.secondary,Font::Small,20);
   }
   fill(1,24,145,432,8,theme.raised);
   if(active)fill(1,24,145,int(live.blend_amount*432),8,live.blend_running?theme.motion:theme.accent);
   label(1,24,163,"K1 SCENE   K2 BARS   STRIP POSITION",theme.text,Font::Small,430);
   label(1,24,184,"SHIFT + STORE CLEARS THE SNAPSHOT",theme.secondary,Font::Small,430);
   advice("STORE: BASE VALUES   RUN: TIMED MORPH");
   return;
  }
  label(0,24,80,"SCENES",theme.secondary,Font::Small,70);
  label(0,110,80,"LIVE:",theme.secondary,Font::Small,45);value(0,158,76,30,p.active_scene+1,matches?theme.teal:theme.text,Font::Body,0);
  if(selected!=p.active_scene)label(0,205,80,"SELECTED IS NOT LIVE",theme.amber,Font::Small,220);
  for(unsigned i=0;i<16;++i){int x=10+int(i%4)*117,y=100+int(3-i/4)*26;bool active=matches && p.active_scene==i,queued=perf.pending_scene()==int(i),focus=selected==i;
   const uint16_t sounding=uint16_t(~p.scenes[i].mute_mask);
   relief(0,x,y,109,23,focus?theme.raised:theme.surface);if(focus)selected_mark(0,x,y,109,23);if(queued || (active && perf.playing()))fill(0,x+2,y,105,3,queued?theme.warn:theme.motion);if(queued)pending_sweep(0,x,y,109,23,perf.display_bar_phase(),theme.amber);
   value(0,x+7,y+1,25,i+1,active && perf.playing()?theme.motion:theme.text,Font::Body,0);
   label(0,x+39,y+3,queued?"NEXT":active?(perf.playing()?"LIVE":"STOPPED"):focus?"SELECTED":"",queued?theme.amber:theme.secondary,Font::Small,63);
   activity_strip(0,x+39,y+17,sounding,active && perf.playing()?theme.motion:theme.secondary);}
  advice(perf.select_held()?"SELECT + PAD: STORE CURRENT":perf.scene_auto()?"AUTO MORPH ON   SHIFT + TOP 6: MORPH":"PAD: LAUNCH   SHIFT + TOP 6: MORPH");
  panel(1,10,79,460,128);label(1,24,85,"SCENE",theme.secondary,Font::Small,55);value(1,80,80,30,selected+1,theme.teal,Font::Body,0);label(1,129,85,(perf.pending_scene()>=0 && p.chain.enabled)?"FOLLOW UNTIL LAUNCH":"PATTERN FOR EACH TRACK",theme.secondary,Font::Small,220);label(1,350,85,perf.launch_quantized()?"NEXT BAR":"IMMEDIATE",theme.teal,Font::Small,105);
  label(1,24,103,"CELL: TRACK No. -> PATTERN No.   -- = TRACK OFF",theme.secondary,Font::Small,430);
  const auto& scene=p.scenes[selected];for(unsigned t=0;t<16;++t){int x=24+int(t%8)*53,y=122+int(t/8)*34;bool stopped=(scene.mute_mask&(1u<<t))!=0;bool diff=scene.pattern_for_track[t]!=p.clips[t].pattern;relief(1,x,y,49,29,theme.raised);value(1,x+2,y+1,20,t+1,theme.secondary,Font::Small,0);if(stopped)label(1,x+24,y+3,"--",theme.disabled,Font::Small,23);else value(1,x+24,y+1,23,scene.pattern_for_track[t]+1,theme.text,Font::Small,0);if((!stopped)!=p.clips[t].playing || (diff && !stopped))fill(1,x+24,y+24,20,2,theme.amber);}
  unsigned starts=0,stops=0,changes=0;
  for(unsigned t=0;t<kTracks;++t){
   const bool next=(scene.mute_mask&(1u<<t))==0;
   if(next!=p.clips[t].playing){if(next)++starts;else ++stops;}
   else if(next && scene.pattern_for_track[t]!=p.clips[t].pattern)++changes;
  }
  if(selected==p.active_scene && matches)label(1,24,192,"SAME AS LIVE (AMBER LINE = WILL CHANGE)",theme.secondary,Font::Small,430);
  else {
   KnobValue summary;summary.number(starts,0);summary.append("START");summary.number(stops,0);summary.append("STOP");summary.number(changes,0);summary.append("PATTERN");
   label_band(1,24,189,432,16,summary.text,theme.amber,Font::Body);
  }
 }
auto UiRenderer::song(const ProjectState& p,const Performance& perf) -> void{
  const auto& s=p.song;unsigned count=s.length?s.length:p.chain.length,cur=count && perf.song_cursor()<count?perf.song_cursor():0;
  auto duration=[&](unsigned i){if(s.length)return song_section_ticks(s.sections[i]);unsigned scene=p.chain.scenes[i];return uint32_t(p.chain.follow[scene].bars?p.chain.follow[scene].bars:p.chain.bars)*kSongTicksPerBar;};
  bool captured=s.length && s.sections[cur].ticks;uint32_t total=0;for(unsigned i=0;i<count;++i)total+=duration(i);
  label(0,24,85,s.length?"SONG / SECTION TIMELINE":"SONG / EMPTY",theme.secondary,Font::Body,300);
  if(!s.length && count)badge(0,320,80,140,"CHAIN PREVIEW",theme.amber);
  if(perf.playing() && perf.visual().song_active)label(0,382,85,"PLAY",theme.motion,Font::Body,70);
  unsigned first=cur/8*8,last=first+8<count?first+8:count;uint32_t shown=0;for(unsigned i=first;i<last;++i)shown+=duration(i);
  int x=16;for(unsigned i=first;i<last;++i){int w=32+int(float(448-32*(last-first))*float(duration(i))/float(shown?shown:1));bool sel=i==cur,playing=perf.visual().song_active && perf.visual().song_section==i;bool cap=s.length && s.sections[i].ticks;unsigned sc=s.length?s.sections[i].scene:(i<p.chain.length?p.chain.scenes[i]:0);relief(0,x,111,w-4,54,sel?theme.raised:theme.surface);if(playing)fill(0,x+2,111,w-8,3,theme.motion);if(sel)selected_mark(0,x,111,w-4,54);
   value(0,x+6,112,w-16,i+1,theme.secondary,Font::Small,0);
   if(cap)label_band(0,x+4,128,w-12,17,w>=58?"SNAP":"S",theme.amber,Font::Small);else if(w>=66){label(0,x+6,130,"SC",theme.secondary,Font::Small,22);value(0,x+26,126,w-34,sc+1,theme.text,Font::Body,0);}else value(0,x+3,128,w-10,sc+1,theme.text,Font::Small,0);
   value(0,x+6,146,w-16,float(duration(i))/kSongTicksPerBeat,theme.secondary,Font::Small,duration(i)%kSongTicksPerBeat?1:0);x+=w;}
  if(perf.playing() && perf.visual().song_active && perf.visual().song_ticks)progress(0,16,178,448,4,perf.display_song_tick()/float(perf.visual().song_ticks),theme.teal);
  advice(perf.song_controls().recording?"Top5: END TAKE   Top6: CANCEL TAKE":"Top5: REC ARRANGE   Top6: SKELETON");
  if(!count && perf.scene_take_requested()){
   label_band(0,24,112,428,24,"Recording arrangement",theme.danger,Font::Heading);
   label_band(0,24,142,428,20,"Launch scenes or clips to build sections.",theme.text,Font::Body);
   label_band(1,24,112,428,24,"Finish the take",theme.text,Font::Heading);
   label_band(1,24,142,428,20,"TOP 5   END TAKE",theme.accent);
   label_band(1,24,165,428,20,"TOP 6   CANCEL TAKE",theme.secondary);
   label_band(1,24,190,428,16,perf.scene_take_status(),theme.warn);
   return;
  }
  if(!count){
   label_band(0,24,112,428,24,"Create a section",theme.text,Font::Heading);
   label_band(0,24,142,428,20,"TOP 7   ADD THE CURRENT SCENE",theme.accent);
   label_band(0,24,165,428,20,"TOP 6   BUILD A SONG SKELETON",theme.secondary);
   label_band(1,24,112,428,24,"Record an arrangement",theme.text,Font::Heading);
   label_band(1,24,142,428,20,"TOP 5   REC ARRANGE",theme.accent);
   label_band(1,24,165,428,20,"Launch scenes and clips during the take.",theme.secondary,Font::Body);
   if(perf.scene_take_status()[0])label(1,24,192,perf.scene_take_status(),theme.amber,Font::Small,440);
   return;
  }
  unsigned scene=s.length?s.sections[cur].scene:p.chain.scenes[cur];const auto& sec=s.sections[cur];
  label(1,24,85,"SECTION",theme.secondary,Font::Body,100);value(1,140,79,60,cur+1,theme.text,Font::Number,0);
  if(captured){
   label_band(1,215,82,158,18,"SNAPSHOT (FROZEN CLIPS)",theme.amber,Font::Small);number_band(1,375,82,71,18,sec.ticks,theme.text,Font::Body);label_band(1,451,82,15,18,"t",theme.secondary,Font::Small);
   label(1,24,118,"PATTERN FOR EACH TRACK",theme.secondary,Font::Small,300);
   for(unsigned t=0;t<16;++t){int cx=24+int(t%8)*53,cy=140+int(t/8)*30;bool off=!(sec.playing_mask&(1u<<t)) || (sec.mute_mask&(1u<<t));relief(1,cx,cy,49,25,t==perf.selected_track()?theme.inset:theme.raised);value(1,cx+2,cy+1,20,t+1,theme.secondary,Font::Small,0);if(off)label(1,cx+24,cy+3,"--",theme.disabled,Font::Small,23);else value(1,cx+24,cy+1,23,sec.patterns[t]+1,theme.text,Font::Small,0);}
  } else {
   label_band(1,24,115,100,16,"SCENE",theme.secondary,Font::Body);number_band(1,140,115,60,16,scene+1,theme.teal,Font::Number,0);
   label_band(1,24,148,100,16,"BARS",theme.secondary,Font::Body);number_band(1,140,148,60,16,duration(cur)/kSongTicksPerBar,theme.text,Font::Body,0);
   label(1,230,85,"SCENE LENGTH (BARS)",theme.secondary,Font::Small,150);value(1,386,79,70,song_scene_bars(p,scene),theme.text,Font::Body,0);
   label_band(1,230,115,110,16,"TRANSPOSE",theme.secondary,Font::Small);number_band(1,366,115,60,16,s.length?sec.transpose:0,theme.text,Font::Body,0);
   advice("PADS: MUTE");
  }
  if(perf.scene_take_status()[0])label(1,24,192,perf.scene_take_status(),theme.amber,Font::Small,440);
  else if(!captured){label_band(1,24,189,120,16,"TOTAL BEATS",theme.secondary,Font::Small);number_band(1,150,189,100,16,float(total)/kSongTicksPerBeat,theme.text,Font::Body,1);label(1,270,192,s.loop?"LOOP ON":"LOOP OFF",theme.secondary,Font::Small,90);label(1,365,192,s.enabled?"ENABLED":"DISABLED",s.enabled?theme.teal:theme.secondary,Font::Small,105);}
 }
auto UiRenderer::clips(const ProjectState& p,const Performance& perf) -> void{
  ui::LedFrame leds;perf.led_frame(leds);
  const auto& clip=p.clips[perf.selected_track()];int pending=perf.pending_clip(perf.selected_track());
  unsigned sel=perf.selected_track();uint32_t kind=ui::track_color(p,sel,theme);
  label(0,24,80,"TRACK",theme.secondary,Font::Small,52);value(0,80,76,30,sel+1,theme.teal,Font::Body,0);
  label(0,120,80,"PATTERNS OF THIS TRACK",theme.secondary,Font::Small,300);
  fill(0,440,83,16,8,kind);
  for(unsigned i=0;i<16;++i){int x=10+int(i%4)*117,y=100+int(3-i/4)*26;bool active=clip.pattern==i,queued=pending==int(i),editing=p.active_pattern==i;
   const auto cell=track_at(p,i,sel);uint16_t events=0;for(unsigned s=0;s<cell.length && s<kSteps;++s){bool hit=cell.steps[s].enabled || cell.steps[s].lock_only;if(cell.instrument==Instrument::DrumKit){hit=false;for(unsigned pad=0;pad<16;++pad)hit|=cell.kit.steps[pad][s].enabled;}if(hit)events|=uint16_t(1u<<(s*16/cell.length));}
   relief(0,x,y,109,23,editing?theme.raised:theme.surface);if(editing)selected_mark(0,x,y,109,23);if(queued || (active && perf.playing()))fill(0,x+2,y,105,3,queued?theme.warn:theme.motion);if(queued)pending_sweep(0,x,y,109,23,perf.display_bar_phase(),theme.amber);
   value(0,x+7,y+1,25,i+1,active?theme.text:theme.secondary,Font::Body,0);
   label(0,x+39,y+3,queued?"NEXT":active?(clip.playing && perf.playing()?"LIVE":"STOPPED"):editing?"EDIT":events?"":"EMPTY",queued?theme.amber:theme.secondary,Font::Small,63);
   activity_strip(0,x+39,y+17,events,active?kind:theme.secondary);}
  advice("PAD: LAUNCH PATTERN   SHIFT + PAD: STOP TRACK");
  panel(1,10,79,460,128);
  label(1,24,85,"PLAYING PATTERN",theme.secondary,Font::Small,170);value(1,371,80,70,clip.pattern+1,theme.teal,Font::Number,0);
  label_band(1,24,115,170,16,"EDITING PATTERN",theme.secondary,Font::Small);number_band(1,205,115,50,16,p.active_pattern+1,theme.text,Font::Number,0);
  if(p.active_pattern!=clip.pattern)label(1,270,118,"NOT PLAYING",theme.amber,Font::Small,120);else label(1,270,118,"= PLAYING",theme.secondary,Font::Small,120);
  label_band(1,24,146,60,16,"Length",theme.secondary,Font::Small);number_band(1,85,146,45,16,track_at(p,clip.pattern,sel).length,theme.text,Font::Body,0);label(1,139,149,"steps",theme.secondary,Font::Small,50);
  label(1,247,149,"Launch",theme.secondary,Font::Small,62);label(1,316,149,perf.launch_quantized()?"Next bar":"Immediate",theme.teal,Font::Body,138);
  const auto& follow=track_at(p,p.active_pattern,sel).clip_follow;
  label(1,24,178,"FOLLOW (EDITED PATTERN)",theme.secondary,Font::Small,250);label(1,310,178,clip_follow_name(follow.action),theme.teal,Font::Body,145);
  label(1,24,196,"OVERRIDE ORDER: MANUAL > SCENE > SONG",theme.secondary,Font::Small,430);
 }
auto UiRenderer::mixer(const ProjectState& p,const Performance& perf) -> void{
 const unsigned selected=perf.selected_track(),first=selected/8*8;
 const auto& v=perf.visual();
 const bool fresh=perf.visual_fresh();
 auto decibels=[](char (&out)[24],float peak){
  if(peak<.0000001f)copy_text(out,sizeof out,"-inf");
  else format_value(out,20*log10f(peak),1);
 };
 panel(1,10,79,460,128);
 if(perf.mixer_master()){
  const auto& energy=v.stereo;
  for(unsigned ch=0;ch<2;++ch){
   const int y=85+int(ch)*23;
   float rms=fresh && energy.frames?sqrtf((ch?energy.right:energy.left)/energy.frames):0;
   char value[24];decibels(value,rms);
   label(1,23,y,ch?"R":"L",theme.text,Font::Small,18);
   level_meter(1,48,y+4,322,8,meter_amount(rms),theme.teal);
   aligned_band(1,376,y,76,16,value,theme.text,Font::Small,ui::TextAlign::Right,ui::TextKind::ValueNumber);
  }
  const float product=energy.left*energy.right;
  const bool valid=fresh && product>1e-16f;
  const float corr=valid?fmaxf(-1,fminf(1,energy.cross/sqrtf(product))):0;
  char value[24];
  if(valid)format_value(value,corr,2);else copy_text(value,sizeof value,"--");
  label(1,23,134,"CORR",theme.secondary,Font::Small,52);
  label(1,77,134,"-1",theme.secondary,Font::Small,22);
  fill(1,102,140,225,3,theme.border);
  fill(1,214,136,1,11,theme.secondary);
  if(valid)fill(1,212+int(corr*112),135,5,13,corr<0?theme.danger:theme.teal);
  label(1,334,134,"+1",theme.secondary,Font::Small,28);
  aligned_band(1,376,134,76,16,value,valid && corr<0?theme.danger:theme.text,Font::Small,ui::TextAlign::Right,ui::TextKind::ValueNumber);
  label(1,23,157,"TRACK CLIPS   /   NEWEST FIRST",theme.secondary,Font::Small,409);
  for(unsigned i=0;i<8;++i){
   const unsigned t=perf.recent_clip(i);
   int x=22+int(i)*55;
   relief(1,x,177,49,23,theme.raised);
   if(t<kTracks)format_value(value,t+1,0);else copy_text(value,sizeof value,"--");
   centered_label(1,x,179,49,18,value,t<kTracks?theme.danger:theme.dim,Font::Small);
  }
 }
 for(unsigned t=0;t<kTracks;++t){
  const auto color=ui::track_color(p,t,theme);
  const bool focus=t==selected;
  const float peak=perf.mixer_peak(t);
  char name[24],maximum[24];
  format_value(name,t+1,0);
  if(perf.mixer_peaks()){
   const int x=13+int(t%8)*57,y=82+int(t/8)*62;
   relief(1,x,y,54,59,focus?theme.raised:theme.surface);
   if(focus)selected_mark(1,x,y,54,59);
   centered_label(1,x,y+2,54,18,name,focus?theme.text:theme.secondary,Font::Small);
   level_meter(1,x+4,y+24,46,5,meter_amount(meters_[t].live),color);
   decibels(maximum,peak);
   centered_label(1,x,y+34,54,18,maximum,peak>=1?theme.danger:peak>0?theme.text:theme.secondary,Font::Small);
   if(peak>=1)fill(1,x+5,y+53,44,2,theme.danger);
  }
  if(t<first || t>=first+8)continue;
  const auto& lane=p.audio[t];
  const bool audio=lane.kind!=TrackKind::Instrument;
  const unsigned pattern=audio?0:p.clips[t].pattern;
  const auto tr=track_at(p,pattern,t);
  const bool live=fresh && v.expression_pattern[t]==pattern;
  const auto* params=v.track_parameters[t];
  const float level=audio?lane.gain:live?params[0]:tr.level;
  const float pan=audio?lane.pan:live?params[1]:tr.pan;
  const bool limited=fresh && (v.native_refused&(1u<<t));
  const char* state=perf.mixer_muted(t)?"MUTE":perf.mixer_solo(t)?"SOLO":
                    limited?(v.native_active&(1u<<t)?"HELD":"FULL"):"LIVE";
  mixer_strip(0,10+int(t-first)*58,79,52,128,name,audio?level*.5f:level,pan,
              meter_amount(meters_[t].live),state,focus,color,meter_amount(meters_[t].held));
  if(!focus || perf.mixer_view())continue;
  label(1,24,85,"Track signal path",theme.secondary,Font::Small,190);
  if(fresh && (v.native_active || v.native_refused)){
   KnobValue load;
   load.append("NATIVE");load.number(__builtin_popcount(v.native_active),0);
   load.append("LIMIT");load.number(__builtin_popcount(v.native_refused),0);
   aligned_band(1,218,83,235,16,load.text,v.native_refused?theme.warn:theme.secondary,
                Font::Small,ui::TextAlign::Right);
  }
  static const char* stages[]={"FILTER","DRIVE","CRUSH","COMP","INSERTS","FADER"};
  const bool bypass=tr.frozen_asset<kSampleAssets;
  const auto* inserts=live?v.track_insert[t]:tr.insert_fx;
  const bool enabled[]={
   !bypass && (live?params[2]:tr.cutoff)<.999f,
   !bypass && (live?params[3]:tr.drive)>0,
   !bypass && (live?params[5]:tr.crusher)>.001f,
   !bypass && (live?v.track_compressor[t][5]:tr.compressor[5])>.000001f,
   !bypass && ((!(tr.insert_disabled&1) && inserts[0]>0) || (!(tr.insert_disabled&2) && inserts[4]>0)),
   level>0
  };
  ui::ContentNode nodes[6];
  for(unsigned i=0;i<6;++i)nodes[i]={stages[i],enabled[i]?"ON":"PASS",fresh?meter_amount(v.node_activity[t][i]):0,false,enabled[i]};
  signal_chain(1,24,98,430,nodes,6,color);
  char held[24];
  decibels(held,meters_[t].held);
  decibels(maximum,peak);
  aligned_band(1,24,165,55,20,"Peak",theme.secondary,Font::Body,ui::TextAlign::Left,ui::TextKind::ValueLabel);
  aligned_band(1,85,165,90,20,held,theme.text,Font::Body,ui::TextAlign::Right,ui::TextKind::ValueNumber,true,true);
  aligned_band(1,185,165,80,20,"dBFS",theme.secondary,Font::Body,ui::TextAlign::Left,ui::TextKind::ValueLabel);
  label(1,282,169,"MAX",theme.secondary,Font::Small,48);
  aligned_band(1,335,165,115,20,maximum,peak>=1?theme.danger:theme.text,Font::Body,ui::TextAlign::Right,ui::TextKind::ValueNumber,true,true);
  label(1,24,190,"PAN",theme.secondary,Font::Small,40);label(1,82,190,"L",theme.secondary,Font::Small,12);
  slider(1,104,197,322,(pan+1)*.5f,theme.blue);label(1,439,190,"R",theme.secondary,Font::Small,12);
 }
}

auto UiRenderer::modulation(const ProjectState& p,const Performance& perf) -> void{
  const auto t=track_at(p,p.active_pattern,perf.selected_track());unsigned track=perf.selected_track();panel(0,10,79,460,128);label(0,24,85,"Filter modulation",theme.secondary,Font::Small,400);
  relief(0,24,111,134,31,theme.raised);label(0,35,118,"Sine LFO",theme.blue,Font::Body,112);relief(0,24,164,134,31,theme.raised);label(0,35,171,"Pressure",theme.amber,Font::Body,112);relief(0,301,135,149,43,theme.raised);label(0,315,147,"Post-filter cutoff",theme.teal,Font::Body,120);
  line(0,159,126,301,149,theme.blue,1.5f,60+unsigned(t.lfo_depth*195));line(0,159,179,301,166,theme.amber,1.5f,60+unsigned(t.aftertouch_depth*195));
  panel(1,10,79,460,128);label(1,24,85,"Sine / live phase",theme.secondary,Font::Small,260);float wave[65];for(unsigned n=0;n<65;++n)wave[n]=sinf(float(n)/64*6.2831853f);graph_grid(1,24,111,285,72);polyline(1,24,111,285,72,wave,65,theme.blue,0.8f);float phase=perf.visual().lfo_phase[track];line(1,24+phase*285,109,24+phase*285,186,theme.text);if((perf.visual_fresh()?perf.visual().lfo_synced[track]:t.lfo_sync>=.5f)){label(1,331,106,kLfoDivisions[perf.visual_fresh()?perf.visual().lfo_division[track]:unsigned(t.lfo_division)],theme.text,Font::Number,116);label(1,331,137,"BEAT SYNC",theme.secondary,Font::Small,116);}else{value(1,331,106,116,t.lfo_rate,theme.text,Font::Number,2);label(1,331,137,"Hz",theme.secondary,Font::Small,100);}progress(1,331,176,116,5,t.lfo_depth,theme.blue);label(1,331,152,"Depth",theme.secondary,Font::Small,100);
 }
auto UiRenderer::performance(const ProjectState& p,const Performance& perf) -> void{
  panel(0,10,79,460,128);label(0,24,84,perf.control_all()?(engine_target(perf.control_all_parameter())?target_owner_name(perf.control_all_parameter(),p.unavailable_targets):"Control All / common target"):"A / B sound blend",theme.secondary,Font::Small,400);if(perf.control_all()){label(0,24,114,perf.parameter_name(perf.control_all_parameter()),theme.text,Font::Heading,420);advice("Turn: target / up-down: browse");advice("Press encoder: center / RESET LIVE: clear");}else for(unsigned i=0;i<8;++i){int x=24+int(i%2)*222,y=108+int(i/2)*23;label(0,x,y,target_descriptor(uint16_t(i+1))->name,theme.secondary,Font::Small,93);float a=p.morph_a[perf.selected_track()].values[i],b=p.morph_b[perf.selected_track()].values[i],v=interpolate_parameter(uint16_t(i+1),a,b,perf.morph_position());const auto* d=target_descriptor(uint16_t(i+1));progress(0,x+105,y+8,89,4,(v-d->minimum)/(d->maximum-d->minimum),ui::track_color(p,perf.selected_track(),theme));}
  auto data=ui::engine_visual_data(kMorphVisual,track_at(p,p.active_pattern,perf.selected_track()),perf);draw_visual(1,kMorphVisual,data,perf,perf.visual().sample);

 }
auto UiRenderer::performance_fx_page(const Performance& perf) -> void{
  static const char* names[]={"FILTER","GATER","BIT CRUSH","TAPE STOP","REVERSE","TREMOLO","ISOLATOR","RING MOD","DLY THROW","VERB THROW","VERB FREEZE","PITCH DIVE","PITCH RISE"};
  static const char* repeats[]={"1/8","1/16","1/32","1/64"};
  static const char* morph[]={"MORPH A","A / B","MORPH B"};
  const bool bank_b=perf.performance_fx_bank()!=0;
  section(0,24,77,432,bank_b?"LIVE FX / BANK 2":"LIVE FX / BANK 1");
  for(unsigned pad=0;pad<16;++pad){
   const int x=12+int(pad%4)*115,y=102+int(3-pad/4)*26;
   const unsigned effect=live_fx_pad_effect(pad,bank_b);
   const char* name=pad==0?"REPEAT":pad==1?"FILL":effect?names[effect-1]:pad>=13?morph[pad-13]:"";
   const auto state=perf.pad_feedback(pad);
   const bool queued=state==ui::LedState::Queued;
   const bool active=state==ui::LedState::PerformanceActive || state==ui::LedState::Selected;
   const uint32_t ink=queued?theme.warn:active?theme.motion:theme.secondary;
   relief(0,x,y,110,23,active || queued?theme.raised:theme.surface);
   if(queued || active)fill(0,x,y,queued?2:4,23,ink);
   value(0,x+3,y+3,17,pad+1,*name?ink:theme.dim,Font::Small,0);
   label_band(0,x+24,y,85,23,name,active?theme.text:ink,Font::Small);
  }
  label_band(1,24,177,104,19,"REPEAT RATE",theme.secondary,Font::Small);
  label_band(1,132,177,65,19,repeats[perf.live_repeat_rate()],theme.text,Font::Body);
  label_band(1,214,177,242,19,perf.visual().performance_fx_pending?"QUEUED":perf.performance_fx_latched()?"LATCHED":"HOLD / SHIFT TO LATCH",perf.visual().performance_fx_pending?theme.warn:theme.secondary,Font::Small);
  const bool fresh=perf.visual_fresh();
  const unsigned mode=fresh?perf.visual().performance_fx_actual_mode:0;
  const auto declaration=performance_visual(mode);
  if(mode && declaration.element==VisualElement::Ring){
   VisualData data;data.available=true;data.live=perf.visual().master_peak>.00001f;
   data.phase=data.live?perf.visual().performance_fx_phase:0;data.point=data.live;
   data.layers=1;data.label=declaration.caption;
   draw_visual(1,declaration,data,perf,perf.visual().sample,24,79,432,103);
  }else{
   section(1,24,77,432,"PERFORMANCE BUS");
   label_band(1,24,101,230,24,!fresh?"WAITING FOR AUDIO":mode && mode<=13?names[mode-1]:"LIVE FX OFF",theme.text,Font::Heading);
   if(mode){
    label_band(1,255,101,88,20,"AMOUNT",theme.secondary,Font::Small);
    progress(1,343,109,110,4,perf.visual().performance_fx_amount,theme.accent);
   }
   label_band(1,24,143,100,19,"MAIN OUT",theme.secondary,Font::Small);
   if(fresh)level_meter(1,130,150,323,5,meter_amount(perf.visual().master_peak),theme.accent);
   else label_band(1,130,143,320,19,"--",theme.dim,Font::Small);
  }
  advice(perf.visual().performance_fx_pending?"ARMED / waiting for beat or bar":perf.performance_fx_latched()?"SHIFT + pad: release latch":"Hold pad: play / SHIFT + knobs 4-5: lock");
 }
auto UiRenderer::generate(const ProjectState& p,const Performance& perf) -> void{
  for(unsigned i=0;i<8;++i){if(!*perf.knob_label(i))continue;auto shown=formatted_knob(p,perf,i);value_row(0,24+int(i/4)*224,104+int(i%4)*25,206,23,{perf.knob_label(i),shown.text,perf.knob_normalized(i),ui::ValueShape::Bar,0,true,perf.knob_touched(i)});}const auto t=track_at(p,p.active_pattern,perf.selected_track());panel(1,10,79,460,128);unsigned page=perf.generate_page();
  label(1,24,85,page==0?"Euclidean / trigger conditions":page==1?"Cycle accumulator":page==2?"Timing / velocity groove":page==4?"Step chord arpeggiator":page==5?"HARMONY / WRITE ORDINARY STEPS":"Trigger-clocked lanes",theme.secondary,Font::Small,430);
  if(page==5){unsigned count=harmony_chord_count(track_at(p,p.active_pattern,perf.harmony_source()));label_band(1,24,112,300,16,"SOURCE CHORD STEPS",theme.secondary,Font::Body);number_band(1,351,112,90,16,count,count?theme.teal:theme.warn,Font::Number,0);label(1,24,155,perf.harmony_mode()==HarmonyMode::Bass?"ROOTS AT CHORD POSITIONS":"CHORD TONES / SIXTEENTHS",theme.text,Font::Body,430);label(1,24,184,"GENERATE REPLACES TARGET / ONE UNDO",theme.secondary,Font::Small,430);}
  else if(page==1){static const char* modes[]={"Wrap","Bounce","Clamp"};badge(1,367,83,86,modes[unsigned(t.accumulator.mode)],theme.blue);line(1,26,152,449,152,theme.border);float range=float(t.accumulator.maximum-t.accumulator.minimum);if(range<1)range=1;for(unsigned n=0;n<16;++n){int v=accumulated_pitch(t.accumulator,n);int y=117+int((t.accumulator.maximum-v)/range*61);rounded(1,27+int(n)*27,y,15,4,ui::Geometry::indicator,theme.teal);if(n<15){int next=accumulated_pitch(t.accumulator,n+1);line(1,42+float(n)*27,float(y+2),54+float(n)*27,119+(t.accumulator.maximum-next)/range*61,theme.teal,1,100);}}label(1,24,185,t.accumulator.scale_degrees?"Scale degrees / source preserved":"Semitones / source preserved",theme.secondary,Font::Small,430);}
  else if(page==2){static const char* presets[]={"Straight","Push-pull","Shuffle","Human","Custom"};badge(1,350,83,105,presets[t.groove.preset],theme.teal);line(1,24,149,454,149,theme.border);for(unsigned i=0;i<16;++i){int x=27+int(i)*27,time=groove_timing(t.groove,i)*t.groove.amount/100,vel=groove_velocity(t.groove,i)*t.groove.amount/100;rounded(1,x,147-time/3,15,4,ui::Geometry::indicator,i==perf.generate_cell()?theme.amber:theme.teal);progress(1,x,179,16,3,float(vel+64)/128,theme.blue);}label(1,24,189,"Teal: timing / Blue: velocity",theme.secondary,Font::Small,430);}
  else if(page==4){static const char* modes[]={"Off","Up","Down","Up/down","Random"};badge(1,350,83,105,modes[t.arp_mode],t.arp_mode?theme.teal:theme.secondary);label_band(1,24,116,190,16,"Step subdivisions",theme.secondary,Font::Body);number_band(1,224,116,48,16,1u<<t.arp_rate,theme.text,Font::Number,0);label_band(1,294,116,80,16,"Octaves",theme.secondary,Font::Body);number_band(1,394,116,48,16,t.arp_octaves,theme.text,Font::Number,0);label(1,24,157,"Ratchet multiplies subdivisions",theme.blue,Font::Body,420);label(1,24,182,"Step gate / locks / sound remain active",theme.secondary,Font::Small,430);}
  else if(page==3){static const char* names[]={"Note","Velocity","Gate"};const auto& lane=t.lanes[perf.generate_lane()];badge(1,350,83,105,names[perf.generate_lane()],theme.blue);for(unsigned i=0;i<16;++i){int x=23+int(i)*27;relief(1,x,116,23,58,i==perf.generate_cell()?theme.raised:theme.surface);value(1,x+1,117,21,lane.values[i],i<lane.length?theme.text:theme.disabled,Font::Small,0);value(1,x+1,147,21,lane.duration[i],theme.blue,Font::Small,0);}label(1,24,185,t.lanes_enabled?"Active / lower row: duration in triggers":"Lanes bypassed / source steps active",theme.secondary,Font::Small,430);}
  else{const auto& step=t.steps[perf.selected_step()];value(1,24,106,102,step.probability,theme.text,Font::Number,0);label(1,135,121,"% probability",theme.secondary,Font::Body,130);value(1,312,106,63,step.ratchet,theme.text,Font::Number,0);label(1,386,121,"retrigs",theme.secondary,Font::Body,70);progress(1,24,158,430,6,float(step.probability)/100,theme.teal);label(1,24,181,"Live edits / original event grid",theme.secondary,Font::Small,430);}
 }
auto UiRenderer::modulation_editor(const ProjectState& p,const Performance& perf) -> void{
  unsigned page=perf.modulation_page();if(page==3 && perf.multitimbral()){module_picture(p,perf);return;}const auto t=track_at(p,p.active_pattern,perf.selected_track());
  if(!page){modulation(p,perf);return;}
  panel(0,10,79,460,128);panel(1,10,79,460,128);
  static const char* modes[]={"Replace","Add","Multiply"};
  if(page==1){const auto& a=t.automation[perf.automation_lane()];const auto* d=target_descriptor(a.parameter);label(0,24,85,engine_target(a.parameter)?target_owner_name(a.parameter,p.unavailable_targets):"Step automation / grid clock",theme.secondary,Font::Small,420);unsigned first=(perf.automation_cell()/16)*16;for(unsigned n=0;n<16;++n){unsigned cell=first+n;int x=24+int(n)*27;float lo=a.mode==LayerMode::Add?-(d->maximum-d->minimum):a.mode==LayerMode::Multiply?0:d->minimum,hi=a.mode==LayerMode::Multiply?2:a.mode==LayerMode::Add?d->maximum-d->minimum:d->maximum;float amount=(a.values[cell]-lo)/(hi-lo);relief(0,x,115,21,60,cell==perf.automation_cell()?theme.raised:theme.surface);progress(0,x+6,170-int(ui::clamp01(amount)*47),9,3,1,cell<a.length?theme.blue:theme.disabled);value(0,x,180,21,cell+1,theme.secondary,Font::Small,0);}label(1,24,85,perf.parameter_name(a.parameter),theme.text,Font::Heading,330);badge(1,350,84,105,unavailable_target(a.parameter)?"Unavailable":a.enabled?"Enabled":"Bypassed",a.enabled?theme.teal:theme.secondary);label(1,24,120,modes[unsigned(a.mode)],theme.blue,Font::Body,150);bool percent=a.mode!=LayerMode::Multiply && d->unit[0]=='%' && !d->unit[1];value(1,199,112,211,a.values[perf.automation_cell()]*(percent?100:1),theme.text,Font::Number,a.mode==LayerMode::Multiply?2:d->precision);label(1,423,128,a.mode==LayerMode::Multiply?"x":d->unit,theme.secondary,Font::Small,32);label(1,24,158,"Locks override automation",theme.secondary,Font::Body,430);label(1,24,183,"Every grid step / including silent steps",theme.secondary,Font::Small,430);}
  else if(page==2){const auto& r=p.macros[perf.macro_index()].routes[perf.macro_route()];static const char* curves[]={"LINEAR","SLOW","FAST","SMOOTH"};label(0,24,85,engine_target(r.parameter)?target_owner_name(r.parameter,p.unavailable_targets):"Macro / parameter route",theme.secondary,Font::Small,420);label_band(0,24,115,70,16,"Macro",theme.secondary,Font::Body);number_band(0,105,115,55,16,perf.macro_index()+1,theme.text,Font::Number,0);line(0,180,131,275,131,theme.blue,2);label(0,292,118,perf.parameter_name(r.parameter),theme.teal,Font::Body,161);for(unsigned n=0;n<16;++n){int x=24+int(n)*27;bool on=(r.tracks&(1u<<n))!=0;bool eligible=!engine_target(r.parameter) || p.tracks[n].instrument==target_engine(r.parameter);rounded(0,x,151,22,20,3,on?ui::mix(theme.surface,ui::track_color(p,n,theme),eligible?150:45):theme.raised);if(n==perf.selected_track())outline(0,x,151,22,20,3,theme.text);value(0,x+2,154,18,n+1,on?theme.text:theme.disabled,Font::Small,0);}advice("PADS: TARGETS / SHIFT: SELECT TRACK");advice("TURN: ROUTE   PUSH: TARGET   KNOB 1: MACRO");label(1,24,85,unavailable_target(r.parameter)?"Unavailable / retained":r.enabled?"Route enabled":"Route bypassed",r.enabled?theme.teal:theme.secondary,Font::Body,420);label_band(1,24,118,55,16,"Low",theme.secondary,Font::Body);number_band(1,82,118,135,16,r.low,theme.text,Font::Number,2);label_band(1,240,118,55,16,"High",theme.secondary,Font::Body);number_band(1,304,118,145,16,r.high,theme.text,Font::Number,2);badge(1,24,170,132,modes[unsigned(r.mode)],theme.blue);badge(1,176,170,160,curves[unsigned(r.curve)],theme.teal);badge(1,352,170,92,mod_source_name(r.source),theme.amber);}
  else if(page==4){const auto& n=t.nrpn[perf.nrpn_slot()];label(0,24,85,n.registered?"RPN / raw MIDI value":"NRPN / raw MIDI value",theme.secondary,Font::Small,420);label(0,24,120,"Parameter number",theme.secondary,Font::Body,170);value(0,210,110,140,n.number,theme.teal,Font::Number,0);badge(0,330,165,120,n.enabled?"Enabled":"Disabled",n.enabled?theme.teal:theme.secondary);label(1,24,85,"Value",theme.secondary,Font::Body,150);value(1,24,108,160,perf.knob_value(3),theme.text,Font::Number,0);label(1,24,160,"Sequence / automation / locks / macro",theme.secondary,Font::Small,420);advice("Shift: coarse / knob 5: fine lock");}
  else{label(0,24,85,"External MIDI / local values",theme.secondary,Font::Small,420);label(0,24,108,"Scale / notes",theme.secondary,Font::Body,300);static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};for(unsigned n=0;n<12;++n){int x=24+int(n)*35;bool active=t.scale_mask&(1u<<n);rounded(0,x,134,30,29,ui::Geometry::button,active?theme.raised:theme.surface);label(0,x+5,141,names[(t.scale_root+n)%12],active?theme.text:theme.disabled,Font::Small,23);}advice("Shift + pads: edit scale / pads: track");label(1,24,85,"Clock / note transform",theme.secondary,Font::Small,420);label(1,24,119,p.midi_clock_slave?"Slave tempo follower":"Clock master",theme.text,Font::Heading,420);label(1,24,159,"CC changes / locks / automation / macros",theme.secondary,Font::Small,420);advice("Shift: knobs 1-2 input routing / 8 locate");}
 }
auto UiRenderer::macro_performance(const ProjectState& p) -> void{for(unsigned i=0;i<8;++i){unsigned side=i/4;int y=81+int(i%4)*31;const auto& m=p.macros[i];const ParameterDescriptor* first=nullptr;unsigned count=0;for(const auto& route:m.routes)if(route.enabled){if(!first)first=target_descriptor(route.parameter);++count;}panel(side,10,y,460,27);value(side,20,y+2,22,i+1,m.active?theme.teal:theme.secondary,Font::Body,0);label(side,55,y+5,first?first->name:"No route",theme.secondary,Font::Small,130);if(count)value(side,192,y+2,32,count,theme.blue,Font::Body,0);progress(side,238,y+13,172,4,m.value,m.active?theme.teal:theme.disabled);label(side,420,y+4,m.active?"On":"Off",m.active?theme.teal:theme.secondary,Font::Small,38);}}
}
