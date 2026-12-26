#include "ui_renderer.h"
#include "ui/phrase_view.h"

namespace groove {
namespace {
unsigned rhythm_first(const ProjectState& p,const Performance& perf){
 const auto track=perf.selected_track();
 const auto step=perf.playing() && p.clips[track].playing?perf.position(track):perf.selected_step();
 return step/16*16;
}

unsigned strength(const ConstTrackView& t,unsigned step){
 if(step>=t.length)return 0;
 if(t.instrument!=Instrument::DrumKit)return t.steps[step].enabled?t.steps[step].velocity:0;
 unsigned peak=0;
 for(unsigned pad=0;pad<16;++pad){
  const auto& hit=t.kit.steps[pad][step];
  if(hit.enabled && !t.kit.pads[pad].muted && hit.velocity>peak)peak=hit.velocity;
 }
 return peak;
}
}

// In particular, paste, undo and a second held pad can leave the transport,
// selected step, knob values and the selected pad's LED unchanged.
uint64_t UiRenderer::phrase_signature(const ProjectState& p,const Performance& perf){
 uint64_t hash=1469598103934665603ull;
 auto add=[&](unsigned n){hash=fnv(hash,n);};
 const auto mode=perf.mode();
 const auto selected=perf.selected_track();
 if(mode==UiMode::Pad){
  if(perf.playing())return hash; // transport frames already redraw the body
  const unsigned bank=selected/8*8,first=rhythm_first(p,perf);
  for(unsigned i=bank;i<bank+8;++i){
   const auto t=track_at(p,p.clips[i].pattern,i);
   add(p.clips[i].pattern);add(t.length);add(perf.mixer_muted(i));
   for(unsigned j=first;j<first+16;++j)add(strength(t,j));
  }
  return hash;
 }
 if(mode!=UiMode::Step && mode!=UiMode::Chord && mode!=UiMode::Keyboard)return hash;
 if(mode==UiMode::Step && perf.tracker_view())return hash;
 const bool keys=mode!=UiMode::Step;
 const unsigned track=keys?perf.keyboard_track():selected;
 const auto t=track_at(p,keys && perf.keyboard_pinned()?p.clips[track].pattern:p.active_pattern,track);
 add(track);add(t.length);add(t.root_note);add(t.scale_mask);add(t.scale_root);add(t.transpose);
 if(keys){
  add(p.ui.keyboard_octave[track]);add(perf.chord_shape());add(perf.chord_inversion());
  add(perf.held_pad_mask());add(perf.step_chord_editor());add(perf.keyboard_pinned());add(t.plaits_model);
  for(unsigned pad=0;pad<16;++pad)if(perf.key_held(mk3::pad_logical(pad))){
   const auto pitches=perf.key_pitches(pad);
   add(pad);add(pitches.count);
   for(unsigned i=0;i<pitches.count;++i)add(pitches.notes[i]);
  }
  if(!perf.step_chord_editor())return hash;
 }
 const unsigned count=keys?1:perf.step_overview()?64:16;
 const unsigned first=keys?perf.selected_step():perf.page()*16/count*count;
 for(unsigned i=first;i<first+count;++i){
  const auto& step=t.steps[i];
  add(step.attributes);add(step.enabled);add(step.note);add(step.chromatic);
  add(step.gate);add(step.ratchet);add(step.velocity);add(step.microtiming);add(step.probability);
  for(auto pitch:step.chord)add(pitch);
 }
 return hash;
}

void UiRenderer::clip_rhythm(const ProjectState& p,const Performance& perf){
 const unsigned selected=perf.selected_track(),bank=selected/8*8,first=rhythm_first(p,perf);
 constexpr int grid=134,cell=21;
 label_band(1,10,67,120,19,"CLIP RHYTHM",theme.secondary);
 for(unsigned beat=0;beat<4;++beat){
  const int x=grid+int(beat)*4*cell;
  char step[12];format_value(step,float(first+beat*4+1),0);
  label_band(1,x,67,30,19,step,theme.secondary);
  fill(1,x+27,76,4*cell-32,1,theme.border);
 }
 for(unsigned row=0;row<8;++row){
  const unsigned i=bank+row;
  const auto& clip=p.clips[i];
  const auto t=track_at(p,clip.pattern,i);
  const bool selected_row=i==selected,muted=perf.mixer_muted(i);
  const int y=87+16*int(row);
  const auto ink=muted?theme.disabled:ui::track_color(p,i,theme);
  const auto base=selected_row?theme.raised:theme.surface;
  fill(1,10,y,460,15,base);
  fill(1,10,y,25,15,selected_row?theme.accent:base);
  number_band(1,11,y,20,15,i+1,selected_row?theme.background:theme.secondary,Font::Small,0);
  const auto kind=p.audio[i].kind;
  aligned_band(1,42,y,86,15,muted?"MUTED":track_display_name(t,kind),muted?theme.warn:theme.text,
               Font::Small,ui::TextAlign::Left,ui::TextKind::Cell,false,true);
  if(kind!=TrackKind::Instrument){
   label_band(1,grid,y,300,15,"AUDIO",theme.secondary);
   continue;
  }
  for(unsigned n=0;n<16;++n){
   const int x=grid+int(n)*cell;
   const unsigned step=first+n;
   if(step>=t.length)continue;
   const unsigned v=strength(t,step);
   if(n%4==0)fill(1,x,y+1,1,13,theme.border);
   if(v){
    const int h=3+int(v)*9/127;
    fill(1,x+2,y+13-h,cell-4,h,ink);
    if(!muted)fill(1,x+2,y+13-h,cell-4,1,theme.text);
   }else fill(1,x+cell/2-1,y+7,3,2,theme.border);
   if(perf.playing() && clip.playing && step==perf.position(i))fill(1,x,y,cell-1,2,theme.motion);
  }
 }
}

void UiRenderer::note_roll(const ProjectState& p,const Performance& perf){
 const unsigned track=perf.selected_track(),count=perf.step_overview()?64:16;
 const unsigned first=perf.page()*16/count*count;
 const auto t=track_at(p,p.active_pattern,track);
 const unsigned selected=perf.selected_step();
 constexpr int x=54,width=416,top=90,height=109;
 const bool running=perf.playing() && p.clips[track].playing && p.clips[track].pattern==p.active_pattern;
 int low=128,high=-1;
 uint8_t notes[kStepNotes]{};
 for(unsigned n=first;n<first+count && n<t.length;++n){
  const unsigned size=ui::step_pitches(t,t.steps[n],notes);
  for(unsigned j=0;j<size;++j){
   if(notes[j]<low)low=notes[j];
   if(notes[j]>high)high=notes[j];
  }
 }
 if(high<0)low=high=transform_note(t.root_note,t);
 const int rows=high-low<8?9:high-low+1;
 low=bounded((high+low-rows+1)/2,0,128-rows);
 const auto row_y=[&](int note){return top+(low+rows-note-1)*height/rows;};
 label_band(1,10,67,96,20,"NOTE ROLL",theme.secondary);
 KnobValue event;
 event.append("STEP");event.number(selected+1,0);
 const unsigned held=ui::step_pitches(t,t.steps[selected],notes);
 if(selected>=t.length)event.append("OUTSIDE LOOP");
 else if(!held)event.append(t.steps[selected].lock_only?"LOCK":"REST");
 else for(unsigned i=0;i<held;++i){char text[12];pitch_name(notes[i],text);event.append(text);}
 aligned_band(1,108,67,362,20,event.text,theme.accent,Font::Body,ui::TextAlign::Right);
 for(int row=0;row<rows;++row){
  const int note=low+row,y=row_y(note),h=row_y(note-1)-y;
  if(h<1)continue;
  fill(1,x,y,width,h,ui::black_key(note)?theme.surface:theme.raised);
  if(!(note%12))fill(1,x,y+h-1,width,1,theme.border);
 }
 const int labels[]={0,rows/2,rows-1};
 for(int row:labels){
  char name[12];pitch_name(low+row,name);
  const int center=(row_y(low+row)+row_y(low+row-1))/2;
  label_band(1,10,bounded(center-7,top-3,top+height-11),40,14,name,theme.secondary);
 }
 for(unsigned col=0;col<count;++col){
  const int left=x+int(col)*width/int(count);
  const int right=x+int(col+1)*width/int(count);
  if(first+col>=t.length)fill(1,left,top,right-left,height,theme.background);
  if(selected==first+col){
   fill(1,left,top,right-left,height,ui::mix(theme.surface,theme.accent,65));
   fill(1,left,top+height,right-left,3,theme.accent);
  }
  if(count==16 || !(col%4))fill(1,left,top,1,height,col%(count/4)==0?theme.border:theme.surface);
  if(col%(count/4)==0){
   char number[12];format_value(number,float(first+col+1),0);
   label_band(1,left,203,35,15,number,theme.secondary);
  }
 }
 const auto ink=ui::track_color(p,track,theme);
 for(unsigned col=0;col<count && first+col<t.length;++col){
  const auto& step=t.steps[first+col];
  const unsigned size=ui::step_pitches(t,step,notes);
  if(!size)continue;
  const auto tone=step.probability && step.velocity?ui::mix(theme.border,ink,85+step.velocity*170/127):theme.disabled;
  for(int hit=0;hit<step.ratchet;++hit){
   const auto span=ui::RollSpan::hit(step,int(col),hit,width,int(count));
   if(span.end<0 || span.start>=width)continue;
   const int begin=bounded(span.start,0,width-1);
   const int len=bounded(span.end-begin-1,1,width-begin);
   for(unsigned n=0;n<size;++n){
    const int y=row_y(notes[n]),h=bounded(row_y(notes[n]-1)-y-2,1,12);
    const int line=bounded(y+1,top,top+height-h);
    fill(1,x+begin,line,len,h,first+col==selected?theme.accent:tone);
    if(len>2)fill(1,x+begin,line,2,h,theme.text);
   }
  }
 }
 const unsigned cursor=perf.position(track);
 if(running && cursor>=first && cursor<first+count)
  fill(1,x+int(cursor-first)*width/int(count),top,2,height,theme.motion);
}

void UiRenderer::key_map(const ProjectState& p,const Performance& perf){
 const bool chord=perf.mode()==UiMode::Chord;
 const bool edit=perf.mode()==UiMode::Keyboard && perf.step_chord_editor();
 const unsigned track=perf.keyboard_track();
 const auto t=track_at(p,perf.keyboard_pinned()?p.clips[track].pattern:p.active_pattern,track);
 bool held=false;
 for(unsigned i=0;i<16;++i)held|=perf.key_held(i);
 const bool preview=chord && !perf.keyboard_pinned() && !held;
 ui::KeyMap keys;
 for(unsigned pad=0;pad<16;++pad){
  const int input=perf.keyboard_note(pad);
  if(input>=0){
   const unsigned base=transform_note(input,t);
   keys.pad[base]=uint8_t(pad+1);
   keys.include(int(base));
  }
  const bool down=perf.key_held(mk3::pad_logical(pad));
  const auto pitches=perf.key_pitches(pad);
  for(unsigned i=0;i<pitches.count;++i){
   keys.include(pitches.notes[i]);
   if(!edit && (down || (preview && !pad)))keys.select(pitches.notes[i]);
  }
 }
 KnobValue title;
 if(edit){
  const auto target=track_at(p,p.active_pattern,perf.selected_track());
  uint8_t notes[kStepNotes]{};
  const unsigned count=ui::step_pitches(target,target.steps[perf.selected_step()],notes);
  for(unsigned i=0;i<count;++i)keys.select(notes[i]);
  title.append("STEP");title.number(perf.selected_step()+1,0);
 }else title.append(preview?"PAD 1 PREVIEW":held?"HELD PADS":"PAD MAP");
 keys.fit();
 label_band(1,10,68,129,22,title.text,theme.secondary);
 if(keys.high<0){
  centered_label(1,10,100,460,92,"No playable pads at this octave",theme.warn,Font::Body);
  return;
 }
 const auto color=preview?theme.accent:edit?theme.mod:theme.motion;
 KnobValue names;
 int total=0,whites=0;
 for(int note=keys.low;note<=keys.high;++note){
  if(!ui::black_key(note))++whites;
  if(!keys.active[note])continue;
  if(total<8){char name[12];pitch_name(note,name);names.append(name);}
  ++total;
 }
 if(total>8){names.append("+");names.number(total-8,0);}
 if(!total && edit)names.append("EMPTY");
 else if(!total){
  int lo=keys.low,hi=keys.high;
  while(lo<hi && !keys.pad[lo])++lo;
  while(hi>lo && !keys.pad[hi])--hi;
  char name[12];pitch_name(lo,name);names.append(name);names.append("-");
  pitch_name(hi,name);names.append(name);
 }
 const auto font=ui::text_width(names.text,Font::Knob)<=328?Font::Knob:Font::Body;
 aligned_band(1,141,68,329,22,names.text,total?color:theme.secondary,font,ui::TextAlign::Right);
 constexpr int left=10,width=460,y=97;
 const int black_width=width*2/(whites*3);
 // White keys are painted first. Accidentals sit on the corresponding seam,
 // so the mapping remains exact even for incomplete end octaves.
 for(unsigned pass=0;pass<2;++pass){
  int index=0;
  for(int note=keys.low;note<=keys.high;++note){
   const bool black=ui::black_key(note);
   const int seam=left+width*index/whites;
   if(!black)++index;
   if(pass!=unsigned(black))continue;
   const int x=black?seam-black_width/2:seam;
   const int w=black?black_width:left+width*index/whites-x;
   const int h=black?56:98;
   const bool active=keys.active[note],mapped=keys.pad[note]!=0;
   const auto face=active?color:black?theme.surface:mapped?theme.text:theme.dim;
   const auto ink=active || !black?theme.background:theme.text;
   if(black)fill(1,x-1,y,w+1,h+2,theme.background);
   fill(1,x,y,w-1,h,face);
   fill(1,x,y+h-4,w-1,4,ui::mix(theme.background,face,155));
   if(active)fill(1,x+w/4,y+h-10,w/2,3,ink);
   if(mapped){
    char n[12];format_value(n,float(keys.pad[note]),0);
    if(ui::text_width(n,Font::Small)<=w-2)centered_label(1,x,y+h-29,w-1,16,n,ink);
    else fill(1,x+w/2-1,y+h-19,2,5,ink);
   }
   if(note%12==0 && (w>=15 || note%24==0)){
    char name[12];pitch_name(note,name);
    label_band(1,x,198,30,18,name,theme.secondary);
   }
  }
 }
}
}
