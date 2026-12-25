#include "ui_renderer.h"
#include "ui/route_display.h"
#include "ui/response_models.h"

namespace groove {
namespace {
// Curves use native display coordinates. Keep labels and grid lines outside
// the filled region so even a flat response has readable limits.
constexpr int left=14,right=466,top=99,bottom=191;
int ordinate(float value){return bottom-int(ui::clamp01(value)*(bottom-top)+.5f);}
void point(ui::Widgets& view,unsigned side,int x,int y,uint32_t ink){
 view.fill(side,x-4,y-4,9,9,view.theme.background);
 view.fill(side,x-3,y-3,7,7,ink);
 view.fill(side,x-1,y-1,3,3,view.theme.background);
}
void grid(ui::Widgets& view,unsigned side,int x,int w){
 for(int i=0;i<=4;++i){
  view.fill(side,x+i*w/4,top,1,bottom-top,view.theme.raised);
  view.fill(side,x,top+i*(bottom-top)/4,w,1,(i==4 || !i)?view.theme.border:view.theme.raised);
 }
}
}

void UiRenderer::send_returns(const ProjectState& p,const Performance& perf){
 const auto& v=perf.visual();
 const bool live=perf.visual_fresh();
 const auto& fx=p.effects;
 const float ms=fmaxf(1,live?v.effects[2]:fx.delay_ms);
 const float feedback=live?v.effects[1]:fx.delay_feedback;
 const float delay_mix=live?v.effects[0]:fx.delay_mix;
 const float beat=60000.f/float(p.tempo?p.tempo:120);
 const float taps=ms/beat;
 const int beats=taps>4?16:taps>2?8:4;
 const int width=right-left;
 label_band(0,left,69,204,21,"DELAY / BEAT GRID",theme.secondary);
 KnobValue timing;timing.number(taps,3);timing.append(taps==1?"BEAT":"BEATS");
 aligned_band(0,220,69,246,21,timing.text,theme.accent,Font::Heading,ui::TextAlign::Right);
 for(int n=0;n<=beats*4;++n){
  const int x=left+n*width/(beats*4);
  fill(0,x,top,1,bottom-top,n%4?theme.surface:theme.border);
 }
 for(int n=0;n<=4;++n){
  char text[12];format_value(text,float(n*beats/4),0);
  centered_label(0,left+n*width/4-11,198,22,16,text,theme.secondary);
 }
 // Each repeat crosses to the other channel in StereoDelay. Heights are
 // relative to the first reflection, with the return mix marked inside.
 float level=1;
 for(int n=1;n<=96 && taps*n<=beats && level>.002f;++n){
  const int x=left+int(taps*n*width/beats+.5f);
  const int y=ordinate(level),w=bounded(int(taps*width/beats*.57f),1,17);
  const int start=bounded(x-w/2,left,right-w+1);
  fill(0,start,y,w,bottom-y+1,ui::mix(theme.surface,theme.accent,95));
  fill(0,start,y,w,2,theme.accent);
  if(delay_mix>0){
   const int wet=ordinate(level*delay_mix);
   fill(0,start,wet,w,bottom-wet+1,theme.accent);
  }
  level*=fabsf(feedback);
 }
 if(live && v.delay_input>.00001f)fill(0,left,ordinate(v.delay_input),3,bottom-ordinate(v.delay_input)+1,theme.motion);
 fill(0,left,bottom+1,width,1,theme.border);

 const auto tail=ui::CombTail::estimate(live?v.effects[4]:fx.reverb_decay,live?v.effects[5]:fx.reverb_damp,v.rate?v.rate:48000);
 const bool dry=(live?v.effects[3]:fx.reverb_mix)<.000001f;
 label_band(1,left,69,278,21,"REVERB / COMB DECAY MODEL",theme.secondary);
 aligned_band(1,300,69,166,21,dry?"RETURN OFF":"RETURN ON",dry?theme.warn:theme.motion,Font::Small,ui::TextAlign::Right);
 constexpr int x=49,w=268;
 grid(*this,1,x,w);
 for(int i=0;i<=2;++i){
  const char* marks[]={"0","-30","-60"};
  aligned_band(1,7,top-8+i*46,35,16,marks[i],theme.secondary,Font::Small,ui::TextAlign::Right);
 }
 // Exponential decay is linear on a dB axis. Both bands use the same time span.
 const float seconds=ceilf(tail.low_seconds*10)*.1f;
 for(int i=0;i<=w;++i){
  const float t=seconds*i/w;
  const int low=ordinate(1-t/tail.low_seconds),hi=ordinate(1-t/tail.high_seconds);
  if(hi>low)fill(1,x+i,low,1,hi-low,ui::mix(theme.surface,theme.mod,74));
  if(hi<bottom)fill(1,x+i,hi,1,bottom-hi,ui::mix(theme.surface,theme.accent,80));
 }
 const float times[]={tail.low_seconds,tail.high_seconds};
 for(int i=0;i<2;++i){
  const auto ink=i?theme.accent:theme.mod;
  const int end=x+int(w*times[i]/seconds);
  line(1,x,top,end,bottom,ink,2);
  fill(1,end-2,bottom-2,5,5,ink);
  label_band(1,337,top+50*i,129,15,i?"8 kHz / -60 dB":"LOW / -60 dB",ink);
  KnobValue text;text.number(times[i],2);text.append("s");
  label_band(1,337,top+16+50*i,129,24,text.text,theme.text,Font::Heading);
 }
 label_band(1,x,198,80,16,"0 s",theme.secondary);
 KnobValue end;end.number(seconds,1);end.append("s");
 aligned_band(1,x+100,198,w-100,16,end.text,theme.secondary,Font::Small,ui::TextAlign::Right);
}

void UiRenderer::compressor_meters(bool track,const float* c,float reduction,float detector){
 const bool enabled=c[5]>.000001f,live=enabled && detector>=0;
 KnobValue key;key.append(track?"TRACK COMP":"MASTER COMP");key.append("/ KEY");
 if(c[6]>0){key.append("TRACK");key.number(c[6],0);}else key.append(track?"SELF":"MASTER");
 label_band(0,left,69,292,20,key.text,theme.secondary);
 aligned_band(0,308,69,158,20,!enabled?"BYPASS":live?"LIVE":"NO INPUT DATA",
              !enabled?theme.warn:live?theme.motion:theme.secondary,Font::Small,ui::TextAlign::Right);
 for(int i=0;i<2;++i){
  const int y=93+i*63;
  const auto ink=i?theme.warn:theme.motion;
  const float amount=!live?0:i?ui::clamp01(ui::reduction_db(reduction)/24):meter_amount(detector);
  label_band(0,left,y,248,18,i?"GAIN REDUCTION":"DETECTOR / THRESHOLD",theme.text,Font::Small);
  KnobValue number;
  if(live && (i || detector>.000001f)){
   number.number(i?fabsf(ui::reduction_db(reduction)):20*log10f(detector),1);number.append("dB");
  }else number.append(live?"-inf dB":"--");
  aligned_band(0,268,y,198,18,number.text,live?ink:theme.disabled,Font::Body,ui::TextAlign::Right);
  for(int n=0;n<38;++n){
   const int pos=i?37-n:n;
   fill(0,left+12*pos,y+23,10,13,n<amount*38?ink:theme.raised);
  }
  if(!i){
   const int threshold=left+int(meter_amount(c[0])*450);
   fill(0,threshold-1,y+20,3,19,theme.text);
  }
  for(int j=0;j<=4;++j){
   char value[12];format_value(value,float((j-4)*(i?6:15)),0);
   centered_label(0,1+j*112,y+39,31,15,value,theme.secondary);
  }
 }
}

void UiRenderer::compressor_picture(unsigned side,const float* c,float reduction,float detector){
 layout_reset();
 constexpr int w=277,x=left;
 const float threshold=20*log10f(fmaxf(.0001f,c[0]));
 const int knee=x+int(meter_amount(c[0])*w);
 label_band(side,x,69,448,21,"GAIN CURVE / BEFORE MAKEUP AND MIX",theme.secondary);
 grid(*this,side,x,w);
 line(side,x,bottom,x+w,top,theme.secondary,1);
 const auto y=[&](float db){return ordinate((db+60)/60);};
 for(int i=knee;i<x+w;++i){
  const float db=-60+60.f*(i-x)/w;
  const int start=y(db),end=y(ui::compressor_out_db(db,threshold,c[1]));
  if(end>start)fill(side,i,start,1,end-start,ui::mix(theme.surface,theme.warn,85));
 }
 const int split=y(threshold);
 line(side,knee,split,knee,bottom,theme.border,1);
 line(side,x,bottom,knee,split,theme.accent,2);
 line(side,knee,split,x+w,y(ui::compressor_out_db(0,threshold,c[1])),theme.accent,2);
 point(*this,side,knee,split,theme.accent);
 if(detector>.000001f && c[5]>.000001f)
  point(*this,side,x+int(meter_amount(detector)*w),ordinate(meter_amount(detector*(1-reduction))),theme.motion);
 label_band(side,x,198,57,16,"-60 dB",theme.secondary);
 centered_label(side,x+60,198,w-120,16,"KEY LEVEL",theme.secondary);
 aligned_band(side,x+w-56,198,56,16,"0 dB",theme.secondary,Font::Small,ui::TextAlign::Right);
 for(int i=0;i<2;++i){
  label_band(side,311,top+i*48,155,15,i?"REDUCTION":"THRESHOLD",theme.secondary);
  KnobValue number;
  if(i && detector<0)number.append("--");
  else{number.number(i?fabsf(ui::reduction_db(reduction)):threshold,1);number.append("dB");}
  label_band(side,311,top+17+i*48,155,24,number.text,i?theme.warn:theme.accent,Font::Heading);
 }
}

void UiRenderer::modulation(const ProjectState& p,const Performance& perf){
 layout_reset();
 const unsigned i=perf.selected_track();
 const auto t=track_at(p,p.active_pattern,i);
 const auto& v=perf.visual();
 const bool live=perf.visual_fresh() && v.pattern[i]==p.active_pattern && v.expression_pattern[i]==p.active_pattern;
 const float base=ui::recipe_channel(t,3,&perf);
 const float depth=ui::recipe_channel(t,7,&perf);
 const float pressure=live?float(v.expression_pressure[i])/127:0;
 // A sleeping voice can have zero smoothed pressure depth. Use the
 // effective setting for the editable range and the snapshot for pressure.
 const float sensitivity=ui::recipe_channel(t,9,&perf);
 const float phase=live?ui::clamp01(v.lfo_phase[i]):0;
 const float rate=ui::recipe_channel(t,8,&perf);
 const bool sync=live?v.lfo_synced[i]:t.lfo_sync>=.5f;
 const unsigned division=live?v.lfo_division[i]:unsigned(t.lfo_division);
 const float low=modulated_cutoff(base,depth,.25f,0,sensitivity);
 const float high=modulated_cutoff(base,depth,.75f,1,sensitivity);
 label_band(0,left,69,275,20,"CUTOFF / MODULATION RANGE",theme.secondary);
 KnobValue range;
 range.number(low*100,0);
 if(high-low>.005f){range.append("-");range.number(high*100,0);}
 range.append("%");
 aligned_band(0,293,69,173,20,range.text,theme.text,Font::Body,ui::TextAlign::Right);
 const auto pos=[](float value){return left+int((right-left)*ui::clamp01(value));};
 for(int n=0;n<3;++n){
  const int y=96+n*41;
  const char* labels[]={"BASE CUTOFF","LFO SWEEP","PRESSURE LIFT"};
  const uint32_t colors[]={theme.accent,theme.mod,theme.warn};
  const int a=pos(n==0?0:n==1?low:base),b=pos(n==2?high:base);
  label_band(0,left,y,238,15,labels[n],colors[n]);
  const char* desc[]={"FILTER SETTING",depth>0?"DOWN FROM BASE":"K3 / ADD DEPTH",sensitivity>0?"UP FROM BASE":"K4 / ADD DEPTH"};
  aligned_band(0,253,y,213,15,desc[n],theme.secondary,Font::Small,ui::TextAlign::Right);
  fill(0,left,y+21,right-left,6,theme.raised);
  if(b>a)fill(0,a,y+21,b-a,6,colors[n]);
  fill(0,pos(base)-1,y+18,2,12,theme.text);
 }
 label_band(1,left,69,300,21,live?"CUTOFF MODEL / LIVE PHASE":"CUTOFF MODEL / ONE CYCLE",theme.secondary);
 KnobValue clock;
 if(sync && division<sizeof(kLfoDivisions)/sizeof(*kLfoDivisions))clock.append(kLfoDivisions[division]);
 else{clock.number(rate,2);clock.append("Hz");}
 aligned_band(1,316,69,150,21,clock.text,theme.text,Font::Heading,ui::TextAlign::Right);
 constexpr int x=53,w=405;
 grid(*this,1,x,w);
 for(int n=0;n<3;++n){
  const char* scale[]={"100%","50%","0%"};
  aligned_band(1,4,top-8+46*n,40,16,scale[n],theme.secondary,Font::Small,ui::TextAlign::Right);
 }
 // A live phase is a cursor on the model. The band spans zero to full
 // pressure, which may be clipped even when the LFO still has headroom.
 int prior=0;
 for(int n=0;n<=120;++n){
  const float u=n/120.f;
  const int px=x+w*n/120,prev=x+w*(n-1)/120;
  const float floor=modulated_cutoff(base,depth,u,0,sensitivity);
  const int y0=ordinate(floor),y1=ordinate(floor+sensitivity);
  const int actual=ordinate(floor+pressure*sensitivity);
  if(n && y0>y1)fill(1,prev,y1,px-prev,y0-y1,ui::mix(theme.surface,theme.warn,80));
  if(n && !(n%2)){
   const int source=ordinate(.5f+.5f*sinf(u*6.283185307f));
   fill(1,px-2,source-1,4,2,theme.secondary);
  }
  if(n)line(1,prev,prior,px,actual,theme.mod,2);
  prior=actual;
 }
 if(live){
  const int px=x+int(phase*w);
  fill(1,px,top,1,bottom-top,theme.secondary);
  point(*this,1,px,ordinate(modulated_cutoff(base,depth,phase,pressure,sensitivity)),theme.motion);
 }
 for(int i=0;i<4;++i)fill(1,x+6*i,205,3,2,theme.secondary);
 label_band(1,x+29,198,60,17,"LFO",theme.secondary);
 fill(1,174,205,22,2,theme.mod);label_band(1,203,198,90,17,"CUTOFF",theme.mod);
 if(sensitivity>0){
  fill(1,324,202,17,8,ui::mix(theme.surface,theme.warn,120));
  label_band(1,348,198,118,17,"PRESSURE",theme.warn);
 }
}

void UiRenderer::macro_transfer(const MacroState& macro,const MacroRoute& r,const Performance& perf){
 static constexpr const char* curves[]={"LINEAR","SLOW","FAST","SMOOTH"};
 static constexpr const char* modes[]={"REPLACE","ADD","MULTIPLY"};
 const bool valid=target_descriptor(r.parameter) && !unavailable_target(r.parameter);
 const auto ink=r.enabled && valid?theme.motion:theme.accent;
 label_band(1,left,69,224,20,!valid?"UNAVAILABLE":r.enabled?"ROUTE ENABLED":"BYPASS / PREVIEW",ink);
 KnobValue mode;mode.append(curves[unsigned(r.curve)]);mode.append("/");mode.append(modes[unsigned(r.mode)]);
 aligned_band(1,240,69,226,20,mode.text,theme.secondary,Font::Small,ui::TextAlign::Right);
 if(!valid)return;
 const float lo=fminf(r.low,r.high),hi=fmaxf(r.low,r.high);
 const auto value_at=[&](float input){
  const float u=macro_curve(input,r.curve);
  return r.mode==LayerMode::Replace?interpolate_target(r.parameter,r.low,r.high,u):r.low+(r.high-r.low)*u;
 };
 const auto y_at=[&](float value){return ordinate(hi>lo?(value-lo)/(hi-lo):.5f);};
 constexpr int w=282;
 grid(*this,1,left,w);
 int prior=y_at(value_at(0));
 for(int n=1;n<=94;++n){
  const int y=y_at(value_at(n/94.f));
  const int x=left+(n-1)*3;
  if(y<bottom)fill(1,x,y,3,bottom-y,ui::mix(theme.surface,ink,55));
  line(1,x,prior,x+3,y,ink,2);prior=y;
 }
 label_band(1,left,198,54,16,"0%",theme.secondary);
 centered_label(1,left+54,198,174,16,mod_source_name(r.source),theme.secondary);
 aligned_band(1,left+228,198,54,16,"100%",theme.secondary,Font::Small,ui::TextAlign::Right);
 const bool is_macro=r.source==ModSource::Macro;
 const float drive=ui::clamp01(perf.visual_fresh()?perf.visual().macro_value[perf.macro_index()]:macro.value);
 if(is_macro){
  const int x=left+int(w*drive);
  fill(1,x,top,1,bottom-top,theme.text);
  point(*this,1,x,y_at(value_at(drive)),theme.text);
 }
 for(int n=0;n<3;++n){
  const char* names[]={"AT 0%",is_macro?"MAPPED":"AT 50%","AT 100%"};
  const int y=94+n*41;
  label_band(1,316,y,149,15,names[n],n==1?ink:theme.secondary);
  const auto d=ui::route_display(r.parameter,r.mode,value_at(n==1 && is_macro?drive:n*.5f));
  KnobValue number;number.number(d.value,d.precision);
  if(*d.unit)number.append(d.unit);
  label_band(1,316,y+14,149,22,number.text,theme.text,Font::Body);
 }
}

void UiRenderer::envelope_picture(ConstTrackView t,const Performance& perf){
 float p[4];ui::envelope_values(t,p,&perf);
 const float hold=.30f,total=p[0]+p[1]+hold+p[3];
 const int w=right-left;
 const int xs[]={left,left+int(w*p[0]/total),left+int(w*(p[0]+p[1])/total),
                 right-int(w*p[3]/total),right};
 const int ys[]={bottom,top,ordinate(p[2]),ordinate(p[2]),bottom};
 label_band(1,left,69,240,20,"ENVELOPE MODEL",theme.secondary);
 aligned_band(1,257,69,209,20,"SUSTAIN SHOWN FOR 300 ms",theme.secondary,Font::Small,ui::TextAlign::Right);
 grid(*this,1,left,w);
 const char* names[]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
 const auto active=synth_edit_knobs(perf);
 for(int i=0;i<4;++i){
  bool edit=false;
  for(unsigned k=0;k<8;++k)if((active&(1u<<k)) && ui::word_contains(perf.knob_label(k),names[i]))edit=true;
  const auto ink=edit?theme.motion:i==2?theme.mod:theme.accent;
  const int width=xs[i+1]-xs[i];
  const auto shade=ui::mix(theme.surface,ink,edit?145:65);
  for(int x=0;x<width;++x){
   const int y=ys[i]+(ys[i+1]-ys[i])*x/width;
   if(y<bottom)fill(1,xs[i]+x,y,1,bottom-y,shade);
  }
  if(i)fill(1,xs[i],top,1,bottom-top,theme.border);
  line(1,xs[i],ys[i],xs[i+1],ys[i+1],ink,edit?3:2);
  centered_label(1,10+115*i,198,115,17,names[i],ink);
 }
 for(int i=1;i<4;++i)point(*this,1,xs[i],ys[i],i==3?theme.mod:theme.text);
}
}
