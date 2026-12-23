// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "layer_controls.h"
namespace groove {
auto UiRenderer::live_tools_page(const ProjectState& p,const Performance& perf) -> void{
 // These surfaces use the full LCD body, including the final rows above the knob legend.
 layout_reset();
 const unsigned track_index=perf.selected_track();
 const auto t=track_at(p,p.active_pattern,track_index);
 auto amount=[&](unsigned side,int x,int y,const char* name,float level){
  level=ui::clamp01(level);
  label(side,x,y,name,theme.secondary,Font::Small,117);
  label(side,x+119,y,level>.001f?"ON":"OFF",level>.001f?theme.teal:theme.dim,Font::Small,30);
  value(side,x+150,y,28,int(level*100+.5f),theme.text,Font::Small,0);
  label(side,x+179,y,"%",theme.secondary,Font::Small,16);
  progress(side,x+197,y+6,234,4,level,theme.teal);
 };
 if(perf.on_perform_page(PerformFxMap)){
  const unsigned group=perf.selected_group();
  const float* ins=t.insert_fx;
  char group_name[]="GROUP A";
  if(group<8)group_name[6]=char('A'+group);
  // The preset snapshot is separate from the audio path.
  line(0,12,83,12,group<8?226:159,theme.border,1);
  line(1,12,83,12,185,theme.border,1);
  fill(0,10,81,5,5,theme.accent);
  if(group<8)fill(0,10,181,5,5,theme.accent);
  static constexpr int stages[]={83,135,184};
  for(int y:stages)fill(1,10,y-2,5,5,theme.accent);
  label(0,20,76,"TRACK FX",theme.text,Font::Bold,210);
  amount(0,20,96,"FILTER",1-t.cutoff);amount(0,20,111,"DRIVE / CRUSH",fmaxf(t.drive,t.crusher));
  amount(0,20,126,"INSERT 1",ins[0] && !(t.insert_disabled&1)?ins[3]:0);
  amount(0,20,141,"INSERT 2",ins[4] && !(t.insert_disabled&2)?ins[7]:0);
  amount(0,20,156,"TRACK COMP",t.compressor[5]);
  label(0,20,176,group<8?group_name:"GROUP FX / UNASSIGNED",theme.text,Font::Bold,230);
  if(group<8){
   const auto& route=p.routing.groups[group];
   amount(0,20,195,"INSERT 1",route.insert_fx[0]?route.insert_fx[3]:0);
   amount(0,20,210,"INSERT 2",route.insert_fx[4]?route.insert_fx[7]:0);
   amount(0,20,225,"DELAY / REVERB",fmaxf(route.send[0],route.send[1]));
  }else amount(0,20,195,"GROUP FX",0);
  label(1,20,76,"MASTER FX",theme.text,Font::Bold,210);
  amount(1,20,96,"DELAY",p.effects.delay_mix);amount(1,20,111,"REVERB",p.effects.reverb_mix);
  label(1,20,129,"LIVE FX",theme.text,Font::Bold,210);
  amount(1,20,148,"PERFORMANCE",perf.visual_fresh() && perf.visual().performance_fx_actual_mode?perf.visual().performance_fx_amount:0);
  amount(1,20,163,"SONG FX",p.effects.live_fx_type?p.effects.live_fx_amount:0);
  amount(1,20,178,"MASTER COMP",p.effects.compressor[5]);
  label(1,20,207,"PRESET FX",theme.text,Font::Bold,210);
  const auto& fx=t.preset_fx;
  amount(1,20,226,"ATTACHED SNAPSHOT",fx.present?fmaxf(fmaxf(fx.delay,fx.reverb),fmaxf(fx.inserts[0] && !(fx.disabled&1)?fx.inserts[3]:0,fx.inserts[4] && !(fx.disabled&2)?fx.inserts[7]:0)):0);
  return;
 }
 if(perf.vowel_page()){
  const bool voice=perf.vowel_voice(),animal=voice && chimera_model(t.chimera)>=3;
  if(!perf.vowel_ready()){
   label(0,24,86,"TALK / VOCAL TRACT FX",theme.text,Font::Bold,430);
   label(0,24,116,"CHOOSE A TRACK INSERT",theme.secondary,Font::Small,430);
   for(unsigned i=0;i<2;++i){
    const int y=139+int(i)*28;
    const unsigned type=unsigned(t.insert_fx[4*i]);
    label(0,24,y,i?"TOP 6":"TOP 5",theme.accent,Font::Small,60);
    label(0,96,y,i?"INSERT 2":"INSERT 1",theme.text,Font::Body,96);
    label(0,196,y,!type?"EMPTY":is_talk(type)?"ENABLE TALK":"REPLACE",type && !is_talk(type)?theme.warn:theme.secondary,Font::Small,103);
    if(type && !is_talk(type))label(0,303,y,track_insert_name(type),theme.text,Font::Small,150);
   }
   label(1,24,88,"TRACK AUDIO  >  VOCAL TRACT",theme.text,Font::Body,430);
   label(1,24,122,"PLAY THE TRACK TO HEAR THE EFFECT",theme.secondary,Font::Small,430);
   label(1,24,150,"PADS: VOWELS     PRESSURE: DRIVE",theme.secondary,Font::Small,430);
   label(1,24,178,"K4: MIX   K5: BODY   K6: TRACK / INPUT",theme.teal,Font::Small,430);
   return;
  }
  const unsigned model=voice?chimera_model(t.chimera):0,slot=perf.vocoder_slot();
  const auto& frame=perf.visual();
  const auto* fx=frame.track_insert[perf.selected_track()]+4*slot;
  const bool follow=!voice && perf.visual_fresh() && frame.pattern[perf.selected_track()]==p.active_pattern &&
    (frame.talk_follow&(1u<<perf.selected_track())) && is_talk(unsigned(fx[0]));
  const unsigned type=perf.vowel_fx();
  const bool external=!voice && talk_external(type);
  const char* target=voice?talk_body_name(model):slot?"TALK / INSERT 2":"TALK / INSERT 1";
  label(0,24,83,target,theme.text,Font::Bold,263);
  aligned_band(0,286,84,168,15,voice?"CHIMERA":external?"INPUT L+R":"TRACK FX",theme.teal,Font::Small,ui::TextAlign::Right);
  for(unsigned i=0;i<(voice?3u:4u);++i){
   const int y=109+int(i)*19;
   char key[]={'K',char('1'+i),0};
   label(0,24,y,key,theme.secondary,Font::Small,26);
   label(0,54,y,perf.knob_label(i),theme.text,Font::Small,140);
   progress(0,198,y+4,171,4,perf.knob_normalized(i),i<2?theme.accent:theme.teal);
   auto value=formatted_knob(p,perf,i);
   aligned_band(0,374,y-2,80,15,value.text,theme.text,Font::Small,ui::TextAlign::Right);
  }
  if(!voice){
   label(1,24,84,"K5  BODY",theme.secondary,Font::Small,79);
   label(1,107,84,talk_body_name(talk_model(type)),theme.text,Font::Body,140);
   aligned_band(1,252,82,201,16,external?"K6  EXTERNAL INPUT":"K6  TRACK AUDIO",external?theme.amber:theme.teal,Font::Small,ui::TextAlign::Right);
  }
  const bool dry=!voice && perf.knob_normalized(3)==0;
  label(0,24,191,dry?"K4: RAISE MIX TO HEAR TALK":follow?"CHIMERA FOLLOW: LIVE XY":"REC + PLAY: WRITE X, Y AND PRESSURE",dry?theme.warn:theme.secondary,Font::Small,430);
  vowel_map(1,follow?fx[1]:perf.knob_normalized(0),follow?fx[2]:perf.knob_normalized(1),animal,76,314);
  return;
 }
 if(perf.vocoder_page()){
  const bool ready=perf.vocoder_ready();
  label(0,24,83,ready?(perf.vocoder_slot()?"TRACK INSERT 2":"TRACK INSERT 1"):"CHOOSE WHICH INSERT TO REPLACE",theme.text,Font::Bold,432);
  label(0,24,110,ready?"MODULATOR: EXTERNAL INPUT":"SELECT INSERT 1 OR 2 TO ENABLE",theme.secondary,Font::Small,432);
  label(1,24,83,"VOCODER / 16 BANDS",theme.text,Font::Bold,432);
  label(0,24,132,"PADS: CARRIER NOTES / SELECT + PAD: TRACK",theme.secondary,Font::Small,432);
  if(ready)for(unsigned i=0;i<16;++i){
   const float level=perf.visual_fresh()?perf.visual().vocoder_bands[track_index][perf.vocoder_slot()][i]:0;
   fill(1,24+int(i)*27,110,22,95,theme.surface);
   const int h=int(ui::clamp01(level)*95);
   if(h)fill(1,24+int(i)*27,205-h,22,h,theme.teal);
  }
  return;
 }
 if(perf.recording_page()){
  char name[32];label(0,24,82,"RECORD BUS",theme.secondary,Font::Small,430);
  label(0,24,104,audio_input_name(perf.capture_source(),name),theme.text,Font::Heading,426);
  label(0,24,141,"CAPTURE AUDIO SAVES THE LAST 4 SECONDS",theme.secondary,Font::Small,430);
  label(0,24,167,perf.recording_status(),theme.teal,Font::Small,432);
  auto signal=ui::pcm_visual(perf,VisualSource::CapturePcm);
  draw_visual(1,kCaptureVisual,signal,perf,perf.visual().sample,24,82,432,119);
  return;
 }
 if(perf.on_perform_page(PerformModule)){
  if(perf.multitimbral())module_picture(p,perf);
  else label(0,24,91,"MIDI CHANNELS 1-16 PLAY TRACKS 1-16",theme.text,Font::Body,440);
  label(1,24,216,perf.multitimbral()?"EXIT RELEASES MIDI NOTES / USE PLAY TO RESUME":"ENTER STOPS THE SEQUENCER AND RELEASES HELD NOTES",theme.warn,Font::Small,436);
  return;
 }
 KnobValue track_name;track_name.append("TRACK");track_name.number(track_index+1,0);
 const unsigned group=perf.selected_group();char group_name[]="GROUP A";
 if(group<8)group_name[6]=char('A'+group);
 static const char* const buses[]={"OFF","MAIN","CUE","MAIN + CUE"};
 const unsigned bus=group<8 && t.output_bus?p.routing.groups[group].output:t.output_bus;
 const char* nodes[]={track_name.text,group<8?group_name:"DIRECT",buses[bus&3]};
 label(0,24,82,"OUTPUT PATH",theme.text,Font::Heading,430);
 for(unsigned i=0;i<3;++i){
  int x=22+int(i)*150;
  relief(0,x,120,120,38,i==0?theme.raised:theme.surface,3);
  centered_label(0,x,120,120,38,nodes[i],i==0?theme.accent:theme.text,Font::Body);
  if(i<2)wire(0,x+122,138,x+148,theme.secondary);
 }
 if(perf.on_perform_page(PerformTools)){
  label(0,24,180,perf.perform_controls().mix_stored?"MIX STORED":"NO MIX STORED",theme.teal,Font::Small,430);
  label(0,24,201,"SHIFT + TOP 5 / 6   STORE / RECALL MIX",theme.secondary,Font::Small,430);
 }
 label(1,24,82,"RECORD SOURCE",theme.text,Font::Heading,430);
 char source[32];label(1,24,112,audio_input_name(perf.capture_source(),source),theme.teal,Font::Body,430);
 label(1,24,143,perf.record_quantized()?"NEXT BAR":"IMMEDIATE",theme.secondary,Font::Small,430);
 label(1,24,170,recording_hint(perf.recording_controls(),perf.record_state()),theme.text,Font::Small,432);
 level_meter(1,24,201,427,4,meter_amount(perf.visual().input_lr[0]),theme.teal);
 level_meter(1,24,209,427,4,meter_amount(perf.visual().input_lr[1]),theme.teal);
}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("Os"),noinline))
#endif
auto UiRenderer::audio_lane_page(const ProjectState& p,const Performance& perf) -> void{
  unsigned t=perf.selected_track();const auto& a=p.audio[t];bool loop=a.kind==TrackKind::Looper;unsigned selected=loop?0:perf.audio_clip_cursor();const auto& clip=a.clips[selected];uint32_t color=ui::track_color(p,t,theme);
  if(perf.on_perform_page(PerformLooper)?!loop:a.kind!=TrackKind::Audio){
   const bool empty=a.kind==TrackKind::Instrument;
   const char* instruction=perf.on_perform_page(PerformLooper)?"TOP5 PREPARE + REC":empty?"TOP2 CREATE AUDIO TRACK":"SELECT AN AUDIO OR EMPTY TRACK";
   label(0,16,82,instruction,theme.text,Font::Bold,450);
   return;
  }
  label(0,16,82,loop?"LOOPER / SIGNAL FLOW":"AUDIO / SONG TIMELINE",theme.text,Font::Bold,450);
  if(loop){
   const unsigned controls[]={1,a.length==LoopLength::Bars?3u:2u,5};
   const char* names[]={"INPUT",a.length==LoopLength::Bars?"BARS":"LENGTH","LEVEL"};
   for(unsigned n=0;n<3;++n){
    int x=22+150*int(n);
    relief(0,x,113,117,38,theme.raised,4);
    label_band(0,x+9,116,98,12,names[n],theme.secondary,Font::Small);
    auto shown=formatted_knob(p,perf,controls[n]);
    aligned_band(0,x+9,129,98,18,shown.text,theme.text,Font::Heading,ui::TextAlign::Left,ui::TextKind::Cell,false,true);
    if(n<2)wire(0,x+118,134,x+148,color);
   }
   line(0,279,153,279,167,theme.dim);line(0,279,167,232,167,theme.dim);line(0,232,167,232,154,theme.dim);
   line(0,228,158,232,154,theme.dim);line(0,236,158,232,154,theme.dim);
   for(unsigned n=0;n<2;++n){
    unsigned control=n?6:4;auto shown=formatted_knob(p,perf,control);
    value_row(0,24+224*int(n),177,206,23,{perf.knob_label(control),shown.text,perf.knob_normalized(control),n?ui::ValueShape::Bipolar:ui::ValueShape::Bar,0,true,perf.knob_touched(control)});
   }
   const auto& frame=perf.visual();
   const bool fresh=perf.visual_fresh();
   VisualData data;
   data.available=clip.asset<kSampleAssets;
   data.point=fresh && data.available && a.enabled && frame.sample_active[t] && frame.sample_slot[t]==clip.asset;
   data.phase=data.point?frame.sample_position[t]:0;
   data.layers=data.available?(perf.audio_undo_available(t)?2:1):0;
   data.recording=fresh && perf.live_recording() && perf.recording_target().track==t && frame.record_active;
   data.recorded=data.available?1:0;
   data.level=data.recording && frame.record_columns?ui::clamp01(frame.record_wave[511]):0;
   data.live=data.point || data.recording;
   data.label=data.available?filename(p.assets[clip.asset].path):data.recording?"RECORDING INPUT":"EMPTY / RECORD A LOOP";
   draw_visual(1,kLoopVisual,data,perf,frame.sample,24,82,430,118);return;
  }else{uint32_t extent=3840*8;for(const auto& c:a.clips)if(c.asset<64 && c.tick+3840>extent)extent=c.tick+3840;for(unsigned n=0;n<9;++n){int x=18+n*54;line(0,x,113,x,184,theme.border,1);}for(unsigned n=0;n<kAudioClips;++n){const auto& c=a.clips[n];if(c.asset>=64)continue;unsigned rate=p.assets[c.asset].metadata.rate;float ticks=rate?float(c.frames)*p.tempo*16/rate:3840;int x=18+int(float(c.tick)/extent*432),w=int(ticks/extent*432);if(w<3)w=3;if(w>450-x)w=450-x;relief(0,x,120+int(n%3)*20,w,16,n==selected?theme.raised:theme.surface);fill(0,x,120+int(n%3)*20,w,3,color);if(n==selected)selected_mark(0,x,120+int(n%3)*20,w,16);}label(0,18,190,"K3 MOVE / K4-5 TRIM / Top6 DUPLICATE",theme.secondary,Font::Small,435);}
  label(1,18,82,perf.live_recording()?recording_hint(perf.recording_controls(),perf.record_state()):!a.enabled?"STOPPED":clip.asset>=64?"EMPTY / RECORD OR BROWSER LOAD":"READY / REAL-TIME AUDIO",perf.live_recording()?theme.red:theme.teal,Font::Small,440);
  scrolling_label(1,18,106,clip.asset<64?filename(p.assets[clip.asset].path):"No audio asset",theme.text,Font::Body,440);
  auto signal=ui::pcm_visual(perf,VisualSource::CapturePcm);draw_visual(1,kCaptureVisual,signal,perf,perf.analysis()?perf.analysis()->sample:perf.visual().sample,18,127,440,64);
  advice("PAGE LEFT: RETURN TO PREVIOUS PAGE");
 }
auto UiRenderer::composition_panel(const ProjectState& p,const Performance& perf) -> void{
 for(unsigned side=0;side<2;++side)fill(side,0,ui::Layout::body_y,480,ui::Layout::body_h,theme.background);
 if(perf.composition_dialog()==3){
  const unsigned tracks=perf.knob_value(1),steps=perf.knob_value(3);
  const auto action=BlockAction(int(perf.knob_value(7)));
  for(unsigned side=0;side<2;++side){
   if(side && action==BlockAction::Clear){
    section(side,24,77,432,"CLEAR SOURCE");
    label_band(side,24,125,432,26,"Selected source cells will be cleared",theme.text,Font::Body);
    continue;
   }
   const unsigned first_track=unsigned(perf.knob_value(side?5:0))-1;
   const unsigned first_step=unsigned(perf.knob_value(side?6:2))-1;
   const unsigned pattern=side?unsigned(perf.knob_value(4))-1:p.active_pattern;
   section(side,24,77,432,side?"DESTINATION / CURRENT CONTENT":"SOURCE / CURRENT CONTENT");
   KnobValue caption;
   caption.append("PAT");caption.number(pattern+1,0);caption.append(" TR");caption.number(first_track+1,0);
   caption.append("-");caption.number(first_track+tracks,0);caption.append(" STEP");caption.number(first_step+1,0);
   caption.append("-");caption.number(first_step+steps,0);
   label_band(side,24,101,432,20,caption.text,theme.text,Font::Body);
   const unsigned columns=steps<16?steps:16;
   if(first_track+tracks>kTracks || first_step+steps>kSteps){
    label_band(side,24,141,432,22,"OUTSIDE TRACK OR STEP RANGE",theme.warn,Font::Body);continue;
   }
   for(unsigned row=0;row<tracks;++row){
    const auto track=track_at(p,pattern,first_track+row);
    for(unsigned col=0;col<columns;++col){
     const unsigned step=first_step+col;
     bool hit=track.steps[step].enabled || track.steps[step].lock_only;
     if(track.instrument==Instrument::DrumKit){
      hit=false;for(unsigned pad=0;pad<16 && !hit;++pad)hit=track.kit.steps[pad][step].enabled;
     }
     int height=64/int(tracks);if(height>15)height=15;
     const int cx=24+int(col)*27,cy=129+int(row)*height,cw=step%4==0?25:23;
     if(hit)relief(side,cx,cy,cw,height-1,theme.accent,2);
     else fill(side,cx,cy,cw,height-1,step>=track.length?theme.border:theme.raised);
    }
   }
   label_band(side,24,194,432,17,steps>16?"FIRST 16 STEPS / LIT = EVENT":"LIT = EVENT",theme.secondary,Font::Small);
  }
  label_band(0,24,214,432,19,perf.notice_error()?perf.notice_text():"TOP 1 APPLY / TOP 2 CANCEL",perf.notice_error()?theme.warn:theme.secondary,Font::Small);
  label_band(1,24,214,432,19,action==BlockAction::Move?"MOVE":action==BlockAction::Clear?"CLEAR":"COPY",theme.text,Font::Body);return;
 }
 for(unsigned side=0;side<2;++side)relief(side,12,76,456,137,theme.surface);
 label(0,24,85,perf.composition_dialog()==2?"DUPLICATE SCENE":"DUPLICATE + VARIATION",theme.text,Font::Heading,430);
 for(unsigned i=0;i<(perf.composition_dialog()==2?1u:2u);++i){auto shown=formatted_knob(p,perf,i);relief(0,19,120+int(i)*34,442,32,theme.raised);value_row(0,24,122+int(i)*34,430,28,{perf.knob_label(i),shown.text,perf.knob_normalized(i),ui::ValueShape::Bar});}
 label(1,24,85,perf.composition_dialog()==2?"SELECTED SCENE > EMPTY SLOT":"EDITED PATTERN > NEXT EMPTY",theme.secondary,Font::Small,430);
 value(1,24,112,70,perf.composition_dialog()==2?perf.scene_duplicate_source()+1:p.active_pattern+1,theme.text,Font::Number,0);
 label(1,24,155,"SOURCE KEPT / ONE UNDO",theme.secondary,Font::Body,430);
 label(1,24,184,perf.notice_error()?perf.notice_text():"TOP 1 APPLY / TOP 2 CANCEL",perf.notice_error()?theme.warn:theme.secondary,Font::Small,430);
}
auto UiRenderer::twin_panel(const Performance& perf) -> void{
 const auto& config=perf.twin_config();bool running=perf.twin_dialog()==2;
 for(unsigned side=0;side<2;++side){fill(side,0,64,480,ui::Layout::overlay_y-64,theme.background);panel(side,10,79,460,128);}
 label(0,24,85,"TWIN / PREPARE",theme.text,Font::Heading,420);
 label(1,24,85,running?(perf.twin_waiting_bar()?"ARMED / NEXT BAR":"AUTO SAMPLING / TRACK ISOLATED"):"SYNTH < > SAMPLE / NEXT BAR",theme.secondary,Font::Small,430);
 label(0,24,111,config.valid()?"RANGE / UP TO 16 ZONES":"INVALID RANGE / MAX 16 NOTES",config.valid()?theme.secondary:theme.warn,Font::Small,350);
 value(0,390,111,55,config.count(),config.valid()?theme.text:theme.warn,Font::Small,0);
 unsigned count=config.count();if(count>16)count=16;
 for(unsigned i=0;i<count;++i){int x=24+int(i)*25;bool current=running && i==perf.twin_note_index();fill(0,x,133,20,8,current?theme.accent:running && i<perf.twin_note_index()?theme.teal:theme.dim);}
 label(1,24,111,running?"NOTE":"DRY TAP / TRACK FX STAY LIVE",theme.secondary,Font::Small,420);
 if(running){value(1,82,111,50,float(perf.twin_note_index()<config.count()?perf.twin_note_index()+1:config.count()),theme.text,Font::Small,0);value(1,180,111,50,float(config.count()),theme.secondary,Font::Small,0);level_meter(1,24,134,410,6,float(perf.twin_progress())/100,theme.teal);}
 static const char* labels[]={"LOW NOTE","HIGH NOTE","INTERVAL","VELOCITY","HOLD MS","LIMIT MS"};
 for(unsigned i=0;i<6;++i){unsigned side=i/4;int x=24+int(i%4)*113;label(side,x,157,labels[i],theme.secondary,Font::Small,105);value(side,x,177,95,perf.knob_value(i),theme.text,Font::Body,0);}
 label(1,250,157,running?"TOP 1 CANCEL":"TOP 1 PREPARE",theme.text,Font::Small,200);label(1,250,180,"SOURCE KEPT UNTIL COMMIT",theme.secondary,Font::Small,200);
 }
}
