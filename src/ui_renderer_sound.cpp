// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "wavetable_warp.h"
namespace groove {
unsigned UiRenderer::synth_edit_knobs(const Performance& perf){
 unsigned touched=0;
 for(unsigned i=0;i<8;++i)if(perf.knob_touched(i) && *perf.knob_label(i))touched|=1u<<i;
 return touched?touched:perf.knob_overlay_mask();
}
auto UiRenderer::synth_signal(const ProjectState& p,ConstTrackView t,const Performance& perf) -> void{
  if(t.instrument==Instrument::Empty){label(0,24,88,"EMPTY TRACK",theme.secondary,Font::Heading,430);advice("TOP 5: ENGINE / choose an instrument");advice("BROWSE: Load a sample, kit or preset");return;}
  if(t.instrument==Instrument::ExternalMidi){label(0,24,86,"Notes / expression / clock",theme.text,Font::Heading,430);label(0,24,124,"SEQUENCER",theme.blue,Font::Small,126);line(0,142,145,288,145,theme.blue,2);line(0,280,140,288,145,theme.blue,2);line(0,280,150,288,145,theme.blue,2);label(0,308,124,"MIDI OUT",theme.teal,Font::Small,145);advice("TOP 4: MIDI / TOP 5: ENGINE");label(0,24,197,"External audio is not measured here",theme.secondary,Font::Small,430);return;}
  const unsigned view=perf.instrument_view();
  const bool articulation=t.instrument==Instrument::Chimera && (view==2 || view==4);
  const auto* details=synth_detail_bank(t.instrument,view);
  const char* page=details?details->name:articulation?(view==2?"ARTICULATION 1/2":"ARTICULATION 2/2"):view<4?perf.soft_label(view):"";
  scrolling_label(0,24,82,track_display_name(t),theme.text,Font::Body,242);
  KnobValue mode;
  if(t.instrument==Instrument::Chimera && view==0){
   mode.append(kChimeraPrograms[bounded(int(t.chimera.values[ChimeraProgram-kChimeraMacroCount]),0,int(ChimeraBestiary))]);
   mode.append("/ TOP 4: VOICE");
   page=mode.text;
  }
  aligned_band(0,270,80,184,16,page,theme.secondary,Font::Small,ui::TextAlign::Right);
  line(0,24,98,454,98,theme.border);

  const unsigned active=synth_edit_knobs(perf);
  if(active && !(active&(active-1))){
   unsigned i=unsigned(__builtin_ctz(active));
   char key[]={'K',char('1'+i),0};
   label(0,24,108,key,theme.accent,Font::Body,25);
   scrolling_label(0,55,105,perf.knob_label(i),theme.text,Font::Heading,395);
   auto shown=formatted_knob(p,perf,i);
   scrolling_label(0,24,129,shown.text,theme.text,Font::Number,264);
   const float position=ui::clamp01(perf.knob_display_normalized(i));
   const auto id=perf.knob_parameter(i);
   const auto* d=id?target_descriptor(id):nullptr;
   const int x=24,w=430,rail=165,point=x+int(position*(w-1));
   fill(0,x,rail,w,3,theme.border);
   int start=x;
   if(d && d->minimum<0 && d->maximum>0)
    start+=int((-d->minimum)/(d->maximum-d->minimum)*(w-1));
   fill(0,point<start?point:start,rail,1+__builtin_abs(point-start),3,theme.accent);
   line(0,point,rail-3,point,rail+5,theme.text,2);
   if(d && d->maximum>d->minimum && perf.knob_reset_available(i)){
    const float initial=ui::clamp01((d->initial-d->minimum)/(d->maximum-d->minimum));
    const int mark=x+int(initial*(w-1));
    line(0,mark,rail+5,mark,rail+9,theme.secondary);
    label(0,bounded(mark-21,x,x+w-52),rail+11,"DEFAULT",theme.secondary,Font::Small,52);
    aligned_band(0,288,136,166,16,"TOUCH + ERASE: RESET",theme.secondary,Font::Small,ui::TextAlign::Right);
   }
   if(perf.synth_fine_target(i))
    aligned_band(0,225,149,229,13,"TOUCH + TURN 4-D FOR FINE",theme.secondary,Font::Small,ui::TextAlign::Right);
   if(d && d->apply_timing==ApplyNextTrigger)
    aligned_band(0,285,116,169,14,"NEXT TRIGGER",theme.secondary,Font::Small,ui::TextAlign::Right);
   return;
  }

  for(unsigned i=0;i<8;++i){
   const char* name=perf.knob_label(i);if(!*name)continue;
   uint16_t id=perf.knob_parameter(i);const auto* d=id?target_descriptor(id):nullptr;
   ui::ValueShape shape=d && d->minimum<0?ui::ValueShape::Bipolar:d && d->interpolation==Interpolation::Discrete?ui::ValueShape::Segments:ui::ValueShape::Bar;
   if(engine_target(id)){
    const auto* declaration=engine_parameter(target_engine(id),target_local(id));
    if((declaration && declaration->choice_count) || id==engine_target(Instrument::Chimera,ChimeraSceneSpeak) ||
       id==engine_target(Instrument::Chimera,ChimeraTalkOutput))shape=ui::ValueShape::Chip;
   }
   const bool selected=active&(1u<<i);
   const int x=24+int(i/4)*224,y=102+int(i%4)*24;
   char key[]={'K',char('1'+i),0};
   label_band(0,x,y,21,17,key,selected?theme.accent:theme.secondary,Font::Small);
   auto shown=formatted_knob(p,perf,i);
   value_row(0,x+23,y,183,21,{name,shown.text,perf.knob_display_normalized(i),shape,
    d && d->interpolation==Interpolation::Discrete?unsigned(d->maximum-d->minimum+1):0u,true,selected});
  }
  if(details)advice("TOP 4: NEXT DETAIL PAGE");
  if(t.instrument==Instrument::Chimera){
   const auto program=unsigned(t.chimera.values[ChimeraProgram-kChimeraMacroCount]);
   const bool animal=program==ChimeraBestiary;
   if(view==0){
    switch(program){
     case ChimeraBestiary:advice("TOP 4 > K8: SPECIES   K5: PRESSURE");break;
     case ChimeraBeatbox:advice("C4: KICK   C#4: SNARE   D4: CLOSED   D#4: OPEN");break;
     case ChimeraSpeak:case ChimeraSing:advice("LOAD IPA: FILE > ASSETS > SPEECH");break;
     default:advice("TOP 4 > K1: BODY   K7: MODE   K8: SPECIES");break;
    }
   }
   if(view==3)advice(animal?"K8: SPECIES   SHIFT+K8: VOICE MODE":"K1: BODY   K7: MODE   SHIFT+K8: VOICE MODE");
   if(articulation)advice(animal?(view==2?"HUMAN SETTINGS ONLY   TOP 3: PAGE 2/2":"K1-K6: HUMAN ONLY   K7: UNISON"):
    view==2?"TOP 3: ARTICULATION 2/2":"SHIFT+K5: SCENE SPEAK   SHIFT+K6: TALK OUT");
  }
 }
auto UiRenderer::synth(ConstTrackView t,const Performance& perf) -> void{

  if(perf.instrument_view()==3 && (unsigned(t.instrument)>=unsigned(Instrument::WaveSequence) && unsigned(t.instrument)<=unsigned(Instrument::SpectralFreeze))){panel(1,10,79,460,128);static const char* lanes[]={"Sample","Pitch","Timing","Gate","Shape","Step mod"};label(1,24,85,"Engine lab / independent lanes",theme.secondary,Font::Body,270);label(1,306,85,t.creative.follower_source?"FOLLOW TRK":"FOLLOW MASTER",theme.secondary,Font::Body,104);if(t.creative.follower_source)value(1,414,85,20,t.creative.follower_source,theme.teal,Font::Body,0);value(1,436,85,34,t.creative.follower_amount,theme.teal,Font::Body,0);for(unsigned l=0;l<6;++l){int y=111+int(l)*14;label(1,24,y,lanes[l],l==perf.creative_lane()?theme.teal:theme.secondary,Font::Small,80);for(unsigned n=0;n<8;++n){int x=111+int(n)*41;rounded(1,x,y,35,11,3,n<t.creative.length[l]?theme.raised:theme.background);if(l==perf.creative_lane() && n==perf.creative_cell())fill(1,x+3,y+2,9,2,theme.amber);progress(1,x+3,y+7,29,2,float(t.creative.value[l][n])/127,theme.teal);}}return;}

  const auto* engine=engine_descriptor(unsigned(t.instrument));if(!engine)return;auto declaration=engine->visual;
  if(perf.instrument_view()==1 && !perf.wave_profile()){tone_picture(1,t,perf.visual().rate,&perf);return;}
  if(engine->page.hero==HeroVisual::VocalTract){chimera_picture(perf);return;}
  if(perf.instrument_view()==2 && (engine->instrument.envelope&EnvelopeEditable))declaration={VisualElement::Curve,VisualSource::Envelope,VisualCadence::Audio,VisualFallback::Parameters,ResponseModel::None,"AMPLITUDE ENVELOPE"};
  if(t.instrument==Instrument::Fm6 && (perf.instrument_view()==0 || synth_detail_bank(t.instrument,perf.instrument_view()))){
   const auto* bank=synth_detail_bank(t.instrument,perf.instrument_view());
   const bool detune=bank && bank->locals[0]==11;
   label(1,24,83,detune?"OPERATOR DETUNE":"OPERATOR LEVELS",theme.text,Font::Body,300);
   aligned_band(1,308,82,145,16,detune?"-50 ... +50 ct":"0 ... 2.00 x",theme.secondary,Font::Small,ui::TextAlign::Right);
   const unsigned active=synth_edit_knobs(perf);
   for(unsigned op=0;op<6;++op){
    const int x=28+int(op)*71,baseline=detune?136:166;
    const unsigned local=(detune?11:5)+op;
    const float setting=ui::recipe_value(t,local,&perf);
    const int end=detune?baseline-int(setting*.55f):baseline-int(setting*28);
    const bool focus=bank && bank->locals[op]==local && (active&(1u<<op));
    const auto ink=focus?theme.accent:theme.teal;
    fill(1,x,108,52,59,theme.inset);line(1,x,baseline,x+51,baseline,theme.secondary);
    fill(1,x+4,end<baseline?end:baseline,44,1+__builtin_abs(end-baseline),ink);
    char number[24];format_value(number,setting,(detune?1:2)+(focus?1:0));
    centered_label(1,x-3,168,58,14,number,theme.text,Font::Small);
    char name[]={'O','P',' ',char('6'-op),0};centered_label(1,x-3,184,58,14,name,ink,Font::Small);
   }
   return;
  }
  if(t.instrument==Instrument::Wavetable && perf.instrument_view()==kFirstSynthDetailView){
   if(!wavetable_bank_ready()){label(1,24,140,"WAVETABLE BANK UNAVAILABLE",theme.secondary,Font::Body,430);return;}
   VisualData cycle;cycle.available=true;cycle.bipolar=true;cycle.count=128;
   const unsigned track=perf.selected_track();
   const auto& frame=perf.visual();
   const bool sounding=perf.visual_fresh() && frame.instrument[track]==unsigned(Instrument::Wavetable)
    && frame.pattern[track]==perf.editing_pattern() && frame.envelope[track]>=.00001f;
   cycle.label=sounding?"BASE TABLE MODEL / PLAYED PITCH":"BASE TABLE MODEL / C4";
   const unsigned selection=unsigned(t.wavetable.values[WavetableTable]);
   if(selection>=kWavetableFirstAsset){
    label(1,24,118,"USER TABLE",theme.text,Font::Body,430);
    label(1,24,147,"4-D: VIEW LIVE WAVEFORM",theme.secondary,Font::Small,430);return;
   }
   const auto* bank=factory_wavetable(selection);
   const float control=sounding?frame.wavetable_position[track]*127.f:ui::recipe_value(t,0,&perf);
   const float position=bank?bank->position(control):control;
   const unsigned a=unsigned(position),b=a+1<(bank?bank->frames:kWavetableWaves)?a+1:a;
   const unsigned mode=unsigned(ui::recipe_value(t,WavetableWarpMode,&perf));
   const float warp=ui::recipe_value(t,WavetableWarpAmount,&perf);
   const float ratio=ui::recipe_value(t,WavetablePmRatio,&perf);
   const float depth=ui::recipe_value(t,WavetablePmAmount,&perf);
   const auto effective=sounding?frame.wavetable_map[track]:
    wavetable_phase_map(mode,warp,ratio,depth,261.6256f/float(frame.rate?frame.rate:48000),ui::recipe_value(t,7,&perf));
   const auto levels=wavetable_extended_levels(effective);
   auto sample=[&](float phase){
    const float at=wavetable_wrap(phase)*kWavetableSamples;
    const unsigned left=unsigned(at)%kWavetableSamples,right=(left+1)%kWavetableSamples;
    auto read=[&](unsigned wave,unsigned mip){
     const auto* data=bank?bank->wave(wave,mip):kWavetableData[wave][mip];
     return data[left]+(data[right]-data[left])*(at-float(left));
    };
    auto table=[&](unsigned mip){const float first=read(a,mip);return first+(read(b,mip)-first)*(position-a);};
    const float hi=table(levels.mip);
    return (hi+(table(levels.next)-hi)*levels.blend)/32767.f;
   };
   for(unsigned i=0;i<cycle.count;++i){
    const float phase=float(i)/float(cycle.count-1);
    float shape;
    if(effective.spectral)shape=wavetable_spectral_sample(effective,effective.step,phase,phase*effective.ratio,position,levels.mip,levels.blend,bank);
    else {
     const auto map=wavetable_read_phases(phase,effective.mode,effective.warp,phase*effective.ratio,effective.pm);
     const float first=sample(map.first);shape=first+(sample(map.second)-first)*map.blend;
    }
    cycle.values[i]=ui::clamp01(.5f+.5f*shape);
   }
   visual_element(1,24,82,430,118,{VisualElement::Curve},cycle,theme.teal);
   return;
  }
  if(t.instrument==Instrument::Formant && perf.instrument_view()==0){
   float frequencies[2];formant_frequencies(4*ui::recipe_value(t,1,&perf),exp2f(ui::recipe_value(t,2,&perf)/12),frequencies[0],frequencies[1]);
   label(1,24,83,"VOWEL FORMANTS",theme.text,Font::Body,225);
   aligned_band(1,260,82,192,16,"BASE FREQUENCIES",theme.secondary,Font::Small,ui::TextAlign::Right);
   for(unsigned i=0;i<2;++i){
    const int row=115+int(i)*37;
    label(1,24,row,i?"F2":"F1",theme.secondary,Font::Body,36);
    const uint32_t ink=i?theme.accent:theme.teal;
    const float pos=ui::clamp01(log2f(frequencies[i]/64)/8);
    const int marker=70+int(pos*282);
    line(1,70,row+7,352,row+7,theme.border,2);
    line(1,marker,row+2,marker,row+12,ink,3);
    char number[24];format_value(number,frequencies[i],0);
    aligned_band(1,367,row-2,58,19,number,theme.text,Font::Body,ui::TextAlign::Right);
    label(1,432,row+2,"Hz",theme.secondary,Font::Small,22);
   }
   label(1,70,181,"64 Hz",theme.secondary,Font::Small,60);
   aligned_band(1,260,179,94,16,"16 kHz",theme.secondary,Font::Small,ui::TextAlign::Right);
   return;
  }
  if(t.instrument==Instrument::PhaseDist && perf.instrument_view()==0){
   VisualData cycle;cycle.available=true;cycle.count=128;cycle.bipolar=true;
   const unsigned shape=unsigned(ui::recipe_value(t,0,&perf));
   const float depth=ui::recipe_value(t,1,&perf);
   cycle.label="OSCILLATOR CYCLE  /  BASE DISTORTION";
   for(unsigned i=0;i<cycle.count;++i)cycle.values[i]=.5f+.5f*sinf(6.2831853f*phase_distortion_map(float(i)/127,shape,depth));
   visual_element(1,24,82,430,118,{VisualElement::Curve},cycle,theme.teal);
   return;
  }
  if(declaration.source==VisualSource::SamplePeaks){sample_picture(t,perf);return;}
  if(perf.instrument_view()==0 && declaration.recipe!=VisualRecipe::Controls){
   auto model=ui::control_recipe(t,false,&perf);
   if(model.presentation==VisualElement::Curve){
    model.label=declaration.recipe==VisualRecipe::Fm2?"FM CYCLE  /  FILTER MODEL":"OSCILLATOR MIX  /  FILTER MODEL";
    visual_element(1,24,82,430,118,declaration,model,theme.teal);
    return;
   }
  }
  auto data=ui::engine_visual_data(declaration,t,perf);draw_visual(1,declaration,data,perf,perf.analysis()?perf.analysis()->sample:perf.visual().sample);

 }

}
