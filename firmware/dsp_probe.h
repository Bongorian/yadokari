#pragma once
#include "mk3_audio.h"
#include "project_storage.h"
#include "../src/session_files.h"
#include "../src/dsp_probe_workload.h"
#include "../src/dsp_wavetable_fixture.h"
#include "../src/alloc_policy.h"
#include <circle/logger.h>
#include <circle/timer.h>
// Primary/task owner only. The audio core only sees Engine's fixed profiler.
class CDspProbe {
 enum Phase {Idle,Onset,Prepare,Warmup,Measure,Closing,Restore,Restoring};Phase phase_=Idle;
 groove::ProjectState* original_=nullptr;groove::ProjectState* candidate_=nullptr;
 groove::WavView original_views_[64]{},views_[64]{};
 uint8_t pcm_[512*2]{};bool optimization_=false,thermal_=false,peak_=false,chimera_=false,blend_=false,talk_=false;bool sf_ready_=false,aborted_=false,triggered_=false,measured_=false;unsigned bank_=0,program_=0,case_=0,window_=0,case_missing_=0,suite_missing_=0,last_missing_=0;
 const char* sf_path_="GROOVE/LOADTEST.SF2";
 bool sf_started_=false,sf_done_=false;
 unsigned onset_count_=0,onset_due_=0,onset_target_=0;
 bool onset_down_=false;
 unsigned texture_lead_before_=0,texture_lead_after_=0,texture_lead_trigger_=0;
 unsigned texture_before_stage_=0,texture_after_stage_=0,texture_before_trigger_=0;
 unsigned revision_=groove::kWave4ProbeRevision;
 unsigned start_ms_=0,window_ms_=0,next_hit_ms_=0,next_tone_ms_=0,suite_ms_=0,restore_generation_=0,sat_round_=0;
 unsigned geometry_queued_=0,geometry_adopted_=0;
 unsigned dump_position_=0,dump_due_=0,measured_ms_=0,window_missing_=0;bool dump_started_=false;
 groove::Engine::ProbeSteals steal_base_{},steal_end_{};
 CMk3Audio::WorkerWindow worker_window_{};CMk3Audio::TimingWindow timing_window_{};
 groove::AudioDeadlineTrace* deadlines_=nullptr;
 void close_window(groove::Engine& engine,CMk3Audio* audio){
  // An unbound audio device has already joined its render worker.
  if(audio && audio==audio_){
   worker_window_=audio->EndWorkerWindow();
   timing_window_=audio->EndTimingWindow();
  }
  if(deadlines_){
   engine.end_stage_profile();
   const unsigned saved=deadlines_->seal();
   CLogger::Get()->Write("dsp",LogNotice,"Deadline case %u saved %u lost %u",case_,saved,deadlines_->lost());
  }
 }
 CMk3Audio* audio_=nullptr;groove::UiMode original_mode_=groove::UiMode::Pad;
 groove::DspCondition condition()const{
  // Case 178 of revision 7: 16 VA tracks with TALK, plus 15 second inserts.
  if(peak_){
   using C=groove::DspCondition;using I=groove::Instrument;
   constexpr C cases[]={{C::Insert,I::VirtualAnalog,0,16,1},
    {C::Insert,I::VirtualAnalog,groove::kTalkFx,16,1},
    {C::Insert,I::VirtualAnalog,groove::kTalkFx,16,1,15},
    {C::Native,I::Texture,1,16,1},{C::Chain,I::DrumKit,0,16,1},
    {C::Chain,I::DrumKit,0,16,1}};
   return cases[case_];
  }
  if(chimera_)return {groove::DspCondition::Leaf,groove::Instrument::Chimera,case_%7,1,1};
  if(talk_)return {groove::DspCondition::Insert,groove::Instrument::VirtualAnalog,
                   groove::talk_type(case_%groove::kTalkModels,false),16,1,case_<groove::kTalkModels?0u:15u};
  if(thermal_)return {groove::DspCondition::Insert,groove::Instrument::VirtualAnalog,groove::kTalkFx,16,1,15};
  return optimization_?(case_==0 || case_==2?groove::DspCondition{groove::DspCondition::Voices,groove::Instrument::VirtualAnalog,0,case_==0?4u:2u,8}:groove::DspCondition{groove::DspCondition::Native,groove::Instrument::Texture,0,case_==1?16u:4u,1}):groove::dsp_condition(case_);}
 unsigned end_case()const{return talk_?2*groove::kTalkModels:chimera_?14:peak_?6:thermal_?12:optimization_?4:groove::dsp_case_count();}
 static uint32_t Clock(){uint64_t ticks;asm volatile("isb\n\tmrs %0, cntpct_el0":"=r"(ticks)::"memory");return uint32_t(ticks);}
 static unsigned Frequency(){uint64_t frequency;asm volatile("mrs %0, cntfrq_el0":"=r"(frequency));return unsigned(frequency);}
 static unsigned Millis(){return unsigned(CTimer::GetClockTicks64()/1000);}
 void tone(groove::Engine& engine,unsigned ms){if(int32_t(ms-next_tone_ms_)>=0){engine.submit({groove::CommandType::DiagnosticTone,0,0,1});next_tone_ms_=ms+900;}}
 void trigger(groove::Engine& engine,const groove::DspCondition& c,unsigned ms){
  if(c.kind==groove::DspCondition::Idle || c.kind==groove::DspCondition::Chain)return;
  if(int32_t(ms-next_hit_ms_)<0)return;
  if(c.kind==groove::DspCondition::Saturate){for(unsigned t=0;t<c.tracks;++t)for(unsigned n=0;n<c.notes;++n){groove::Command cmd{groove::CommandType::Trigger,uint8_t(t),uint8_t(n),100};cmd.parameter=1;cmd.scalar=float(48+int((n*3+t*5+sat_round_*11)%40));engine.submit(cmd);}++sat_round_;triggered_=true;next_hit_ms_=ms+500;return;}
  if(triggered_ && groove::dsp_register_bend(c)){
   const uint8_t data=(++sat_round_&1)?127:0;
   for(unsigned t=0;t<c.tracks;++t){groove::Command bend{groove::CommandType::MidiInput,uint8_t(t),data,0xe0};bend.scalar=data;engine.submit(bend);}
   next_hit_ms_=ms+50;return;
  }
  if(triggered_ && !groove::dsp_retrigger(c.engine,c.variant))return;
  for(unsigned t=0;t<c.tracks;++t)for(unsigned n=0;n<c.notes;++n){groove::Command cmd{groove::CommandType::Trigger,uint8_t(t),uint8_t(n),100};cmd.parameter=groove::dsp_retrigger(c.engine,c.variant)?0:1;cmd.scalar=float(groove::dsp_probe_note(c,n));engine.submit(cmd);}
  triggered_=true;next_hit_ms_=ms+500;
 }
 // One line per task interval keeps the CDC log ring bounded. Results remain
 // immutable while draining; timing windows close BEFORE the drain begins.
 static bool dump(groove::Engine& engine,unsigned index,unsigned& position){
  auto& profile=engine.dsp_profile();const auto& s=profile.snapshot();
  if(!position){position=1;if(s.fir_adopted || s.fir_late)CLogger::Get()->Write("dsp",LogNotice,"DSP texture FIR case %u adopted %lu late %lu up-adopted %lu up-late %lu second-down-adopted %lu second-down-late %lu",index,(unsigned long)s.fir_adopted,(unsigned long)s.fir_late,(unsigned long)s.up_adopted,(unsigned long)s.up_late,(unsigned long)s.second_down_adopted,(unsigned long)s.second_down_late);if(index>=groove::dsp_wavetable_start())CLogger::Get()->Write("dsp",LogNotice,"DSP case %u wavetable-osc-peak %u upper-peak %u lower-peak %u",index,s.wt_osc_peak,s.wt_upper_peak,s.wt_lower_peak);CLogger::Get()->Write("dsp",LogNotice,"DSP case %u active-tracts-peak %u",index,s.tract_peak);CLogger::Get()->Write("dsp",LogNotice,"DSP profile case %u freq %u blocks %u sampled %u main-peak %u poly-peak %u control-calls %u control-ticks %lu control-max %u snapshot-max %u",index,Frequency(),s.blocks,s.sampled,s.main_peak,s.poly_peak,s.control_calls,(unsigned long)s.control_ticks,s.control_max,s.snapshot_control_max);CLogger::Get()->Write("dsp",LogNotice,"DSP VA case %u triggers %u ticks %lu max %u params %u ticks %lu max %u",index,s.va_trigger_calls,(unsigned long)s.va_trigger_ticks,s.va_trigger_max,s.va_parameter_calls,(unsigned long)s.va_parameter_ticks,s.va_parameter_max);CLogger::Get()->Write("dsp",LogNotice,"DSP peak case %u total %u visual %u trigger %u params %u visual-max %u visual-ticks %lu",index,s.all_block_max,s.peak_visual,s.peak_va_trigger,s.peak_va_parameters,s.visual_block_max,(unsigned long)s.visual_ticks);return false;}
  if(position==1 && s.peak.stages[0]){
   const auto& p=s.peak;
   CLogger::Get()->Write("dsp",LogNotice,"DSP peak stages case %u ticks control %u events %u tracks %u output %u",index,p.stages[0],p.stages[1],p.stages[2],p.stages[3]);
   CLogger::Get()->Write("dsp",LogNotice,"DSP peak inserts case %u track-a %u track-b %u group-a %u group-b %u leaf %u talk-batch %u",index,p.inserts[0],p.inserts[1],p.inserts[2],p.inserts[3],p.inserts[4],p.inserts[5]);
   for(unsigned t=0;t<16;t+=4)CLogger::Get()->Write("dsp",LogNotice,"DSP peak tracks case %u first %u ticks %u %u %u %u",index,t,p.tracks[t],p.tracks[t+1],p.tracks[t+2],p.tracks[t+3]);
  }
  while(position<=groove::DspProfile::bins){unsigned i=position++-1;const auto& c=profile.counter(i);if(c.calls){CLogger::Get()->Write("dsp",LogNotice,"DSP bin case %u id %u calls %lu frames %lu ticks %lu active %lu max-block %u max-voice-q16 %lu",index,i,(unsigned long)c.calls,(unsigned long)c.frames,(unsigned long)c.ticks,(unsigned long)c.active_ticks,c.max_block_ticks,(unsigned long)c.max_voice_q16);return false;}}
  while(position<=groove::DspProfile::bins+16){unsigned t=position++-groove::DspProfile::bins-1;if(s.layer_reasons[t]){CLogger::Get()->Write("dsp",LogNotice,"DSP layer case %u track %u reason %u",index,t,unsigned(s.layer_reasons[t]));return false;}}
  return true;
 }
public:
 enum class Suite {Full,Stress,Optimization,Wavetable,Thermal,Peak,Chimera,Talk,Blend};
 bool busy()const{return phase_!=Idle;}
 bool start(groove::Engine& engine,groove::ProjectState& project,groove::Performance& ui,groove::SessionFiles& files,CMk3Audio* audio,Suite suite,groove::AudioDeadlineTrace* deadlines=nullptr){
  if(busy() || !audio || !audio->operational() || files.recording_busy())return false;
  deadlines_=deadlines;
  audio_=audio;suite_missing_=last_missing_=audio->worker_missing();suite_ms_=Millis();
  original_=groove::alloc_new<groove::ProjectState>(project);candidate_=groove::alloc_new<groove::ProjectState>();
  if(!original_ || !candidate_){delete original_;delete candidate_;original_=candidate_=nullptr;return false;}
  files.copy_bindings(original_views_);for(auto& view:views_)view={};for(unsigned i=0;i<512;++i){int16_t value=(i%128)<64?8192:-8192;pcm_[2*i]=uint8_t(value);pcm_[2*i+1]=uint8_t(uint16_t(value)>>8);}views_[0]={pcm_,512,48000,1,16,1};
  views_[1]=groove::dsp_wavetable_fixture();
  optimization_=suite==Suite::Optimization;thermal_=suite==Suite::Thermal;peak_=suite==Suite::Peak;blend_=suite==Suite::Blend;chimera_=blend_ || suite==Suite::Chimera;talk_=suite==Suite::Talk;
  revision_=optimization_?groove::kDspProbeRevision:suite==Suite::Wavetable?groove::kWavetableProbeRevision:groove::kWave4ProbeRevision;original_mode_=ui.mode();
  case_=suite==Suite::Wavetable?groove::dsp_wavetable_start():suite==Suite::Stress?groove::dsp_stress_start():0;aborted_=sf_ready_=sf_started_=sf_done_=false;phase_=Prepare;
  unsigned low=~0u,high=0;uint64_t sum=0;for(unsigned i=0;i<256;++i){unsigned a=Clock(),elapsed=Clock()-a;if(elapsed<low)low=elapsed;if(elapsed>high)high=elapsed;sum+=elapsed;}
  CLogger::Get()->Write("dsp",LogNotice,"DSP suite revision %u begin first %u end %u freq %u clock-pair-min %u avg %u max %u deadline-us 500 seed 0x57313001 fx-count %u",revision_,case_,end_case(),Frequency(),low,unsigned(sum/256),high,groove::kFxCount);
  ui.panic();
  if(peak_){
   // Use a quiet, finite resident sample before starting any DSP windows.
   using C=groove::DspCondition;
   groove::make_dsp_probe_project(*candidate_,{C::Voices,groove::Instrument::Sampler,0,1,1});
   auto& track=candidate_->tracks[0];
   track.sample_slot=0;track.sample_loop=false;track.level=.25f;
   auto& asset=candidate_->assets[0];
   groove::copy_text(asset.path,96,"GROOVE/DSP-RESIDENT.WAV");
   asset.metadata.frames=512;asset.metadata.rate=48000;asset.metadata.channels=1;asset.metadata.bits=16;
   if(!engine.stage_project(*candidate_,views_)){aborted_=true;phase_=Restore;return true;}
   project=*candidate_;files.set_bindings(views_);ui.project_loaded();ui.set_mode(groove::UiMode::Pad);
   audio->ReferenceLead(true);onset_due_=CTimer::GetClockTicks()+550000;
   onset_count_=0;onset_down_=false;phase_=Onset;
  }
  return true;
 }
 void service(groove::Engine& engine,groove::ProjectState& project,groove::Performance& ui,groove::SessionFiles& files,CProjectStorage& storage,CMk3Audio* audio,bool stop){
  if(!busy()){return;}unsigned ms=Millis();
  if(audio==audio_ && audio)last_missing_=audio->worker_missing();
  if((stop || audio!=audio_ || !audio || !audio->operational()) && phase_!=Restore && phase_!=Restoring){
   if(phase_==Measure || (phase_==Closing && measured_ && !dump_started_))close_window(engine,audio);
   if(phase_==Onset){
    if(audio && audio==audio_){audio->ReferenceLead(false);audio->FinishOnset();}
    if(onset_down_)ui.pad(12,0x20,0);
   }
   aborted_=true;if(sf_started_ && !sf_done_)storage.cancel_incremental_load();engine.dsp_profile().stop();phase_=Restore;CLogger::Get()->Write("dsp",LogWarning,"DSP suite abort: STOP or audio binding changed");}
  if(phase_==Onset){
   const unsigned now=CTimer::GetClockTicks();
   if(int32_t(now-onset_due_)<0)return;
   if(!onset_down_){
    onset_target_=audio->LeadTarget();
    audio->ArmOnset();
    onset_down_=ui.pad(12,0x10,3072);
    if(!onset_down_){audio->FinishOnset();audio->ReferenceLead(false);aborted_=true;phase_=Restore;}
    onset_due_=now+20000;
   }else{
    const unsigned elapsed=audio->FinishOnset();
    ui.pad(12,0x20,0);onset_down_=false;
    CLogger::Get()->Write("dsp",LogNotice,"DSP pad onset index %u target %u usb-us %u",onset_count_,onset_target_,elapsed);
    ++onset_count_;
    // Sweep the same twelve sub-millisecond phases in both groups.
    // Return to the event loop between deadlines. Never spin on the timer.
    const unsigned settle=onset_count_==12?250000:38000;
    onset_due_=now-now%1000+settle+(onset_count_%12)*1000/12;
    if(onset_count_==12)audio->ReferenceLead(false);
    if(onset_count_==24)phase_=Prepare;
   }
   return;
  }
  if(phase_==Prepare){
   if(case_>=end_case()){phase_=Restore;return;}
   const auto condition=this->condition();case_missing_=last_missing_;measured_=dump_started_=false;window_=window_ms_=0;
   if(condition.engine==groove::Instrument::SoundFont && !sf_done_){
    if(!sf_started_){
     const bool custom=storage.size("GROOVE/LOADTEST.SF2")!=0;
     sf_path_=custom?"GROOVE/LOADTEST.SF2":"ASSETS/SOUNDFONTS/FluidR3 GM.sf2";
     // The installed Factory FluidR3 GM is the known 148398306-byte bank.
     // A custom probe bank records the CRC calculated by the same read job.
     sf_started_=storage.begin_incremental_load(sf_path_,custom?0:0x7886b4e9u);
     if(sf_started_)return;
     sf_done_=true;
    }else{
     const auto result=storage.poll_incremental_load(views_[4]);
     if(result==groove::SampleLoadProgress::Working)return;
     sf_done_=true;
     sf_ready_=result==groove::SampleLoadProgress::Ready && views_[4].soundfont &&
               groove::soundfont_first(views_[4].soundfont,bank_,program_);
    }
    CLogger::Get()->Write("dsp",LogNotice,"DSP SF2 available %u bytes %u crc %08x bank %u program %u",unsigned(sf_ready_),unsigned(storage.size(sf_path_)),groove::soundfont_crc(views_[4].soundfont),bank_,program_);
   }
   // Snapshot costs belong to this profiler window. Disk I/O completes on the control side first.
   if(!engine.dsp_profile().begin(Clock,engine.staged_generation()+1,peak_ && case_==5)){CLogger::Get()->Write("dsp",LogError,"DSP profiler busy case %u",case_);aborted_=true;phase_=Restore;return;}
   engine.chimera_geometry_stats(geometry_queued_,geometry_adopted_);
   groove::make_dsp_probe_project(*candidate_,condition);
   if(blend_){
    auto& group=candidate_->routing.groups[0];
    group.members=1;group.output=1;group.gain=1;
    candidate_->tracks[0].output_bus=1;
    for(unsigned i=0;i<4;++i){
     auto* fx=i<2?&candidate_->tracks[0].insert_fx[0]:&group.insert_fx[0];
     const unsigned base=4*(i%2);
     fx[base]=float(groove::talk_type((case_+i)%groove::kTalkModels,false));
     fx[base+1]=.7f;fx[base+2]=.4f;fx[base+3]=.6f;
    }
   }
   groove::copy_text(candidate_->assets[0].path,96,"GROOVE/DSP-RESIDENT.WAV");candidate_->assets[0].metadata.frames=512;candidate_->assets[0].metadata.rate=48000;candidate_->assets[0].metadata.channels=1;candidate_->assets[0].metadata.bits=16;
   if(condition.engine==groove::Instrument::SoundFont){if(!sf_ready_){engine.dsp_profile().stop();phase_=Closing;window_=0;CLogger::Get()->Write("dsp",LogWarning,"DSP case %u SKIPPED missing valid SoundFont",case_);return;}for(auto& t:candidate_->tracks)if(t.instrument==groove::Instrument::SoundFont){t.soundfont.values[0]=float(bank_);t.soundfont.values[1]=float(program_);}groove::copy_text(candidate_->assets[4].path,96,sf_path_);}
   bool texture=condition.kind==groove::DspCondition::Native && condition.engine==groove::Instrument::Texture;
   if(texture){texture_before_stage_=audio->worker_missing();texture_lead_before_=audio->worker_available();}
   bool ok=engine.stage_project(*candidate_,views_);
   if(texture){texture_after_stage_=audio->worker_missing();texture_lead_after_=audio->worker_available();}
   if(!ok){engine.dsp_profile().stop();phase_=Closing;window_=0;CLogger::Get()->Write("dsp",LogWarning,"DSP case %u REJECTED invalid project/resource",case_);return;}
   project=*candidate_;files.set_bindings(views_);ui.project_loaded();if(condition.kind==groove::DspCondition::Chain)ui.play();
   start_ms_=Millis();next_hit_ms_=next_tone_ms_=start_ms_;triggered_=measured_=false;sat_round_=0;phase_=Warmup;window_=window_ms_=0;
   CLogger::Get()->Write("dsp",LogNotice,"DSP case %u start kind %u engine %u variant %u requested-tracks %u notes %u generation %u",case_,unsigned(condition.kind),unsigned(condition.engine),condition.variant,condition.tracks,condition.notes,engine.staged_generation());return;
  }
  if(phase_==Warmup || phase_==Measure){const auto condition=this->condition();
   if(!triggered_ && condition.kind==groove::DspCondition::Native && condition.engine==groove::Instrument::Texture){texture_before_trigger_=audio->worker_missing();texture_lead_trigger_=audio->worker_available();}
   if(!triggered_ && condition.kind==groove::DspCondition::WavetableUnison)steal_base_=engine.probe_steals();
   // Sweep all five macro targets without retriggering or changing
   // the model. Use the regular command path, including admission.
   if(chimera_ && case_>=7 && triggered_ && int32_t(ms-next_hit_ms_)>=0){
    groove::Command edit{groove::CommandType::SetEngineParameter,0,0,0};
    edit.parameter=sat_round_%5;
    edit.scalar=float((sat_round_*73)%97)/96.f;
    if(engine.submit(edit))++sat_round_;
    next_hit_ms_=ms+8;
   }
   tone(engine,ms);trigger(engine,condition,ms);
   if(phase_==Warmup && uint32_t(ms-start_ms_)>=((chimera_ || talk_)?900u:2000u)){
    if(deadlines_)deadlines_->begin(case_);
    audio->BeginWorkerWindow(deadlines_);audio->BeginTimingWindow();engine.dsp_profile().begin_measurement();if(condition.kind!=groove::DspCondition::WavetableUnison)steal_base_=engine.probe_steals();window_ms_=ms;window_=last_missing_;measured_=true;phase_=Measure;CLogger::Get()->Write("dsp",LogNotice,"DSP case %u warmup-missing %u",case_,last_missing_-case_missing_);}
   if(phase_==Measure && uint32_t(ms-window_ms_)>=((chimera_ || talk_)?3000u:6000u)){engine.dsp_profile().stop();phase_=Closing;}
   return;
  }
  if(phase_==Closing){
   if(!engine.dsp_profile().ready()){return;}
   if(!dump_started_){dump_started_=true;dump_position_=0;dump_due_=ms;if(measured_){steal_end_=engine.probe_steals();close_window(engine,audio);measured_ms_=ms-window_ms_;window_missing_=last_missing_-window_;}}
   if(int32_t(ms-dump_due_)<0)return;
   dump_due_=ms+((chimera_ || talk_)?30u:100u);if(!dump(engine,case_,dump_position_))return;
   const auto c=condition();
   if(measured_ && talk_)CLogger::Get()->Write("dsp",LogNotice,"DSP TALK case %u model %u inserts %u",
     case_,groove::talk_model(c.variant),c.tracks+c.second_inserts);
   if(measured_ && c.engine==groove::Instrument::Chimera){
    if(blend_)CLogger::Get()->Write("dsp",LogNotice,"DSP BLEND case %u inserts %u",case_,unsigned(ui.visual().chimera_mix.talk));
    if(chimera_)CLogger::Get()->Write("dsp",LogNotice,"DSP CHIMERA case %u model %u edits %u",case_,c.variant,sat_round_);
    unsigned queued,adopted;engine.chimera_geometry_stats(queued,adopted);
    CLogger::Get()->Write("dsp",LogNotice,"DSP geometry case %u core2-submitted %u adopted %u",case_,queued-geometry_queued_,adopted-geometry_adopted_);
   }
   if(measured_ && c.kind==groove::DspCondition::WavetableUnison)
    CLogger::Get()->Write("dsp",LogNotice,"DSP unison case %u requested-notes %u refused-notes %u",case_,c.notes*c.tracks,steal_end_.refused-steal_base_.refused);
   if(measured_ && c.kind==groove::DspCondition::Native && c.engine==groove::Instrument::Texture)
    CLogger::Get()->Write("dsp",LogNotice,"Texture case %u missing pre-stage %u staging %u before-trigger-submit %u trigger-to-window %u lead-before %u lead-after %u lead-trigger %u",case_,texture_before_stage_-case_missing_,texture_after_stage_-texture_before_stage_,texture_before_trigger_-texture_after_stage_,window_-texture_before_trigger_,texture_lead_before_,texture_lead_after_,texture_lead_trigger_);
   if(measured_){auto w=worker_window_;auto a=timing_window_;
    CLogger::Get()->Write("dsp",LogNotice,"DSP timing case %u sampled %u sampled-over500 %u other-over500 %u other-max-us %u",
      case_,w.sampled,w.sampled_over500,w.other_over500,w.other_max_us);
    CLogger::Get()->Write("dsp",LogNotice,"DSP queue case %u frames min %u avg %u max %u",case_,
      w.blocks?w.lead_min:0,w.blocks?unsigned(w.lead_sum/w.blocks):0,w.lead_max);
    CLogger::Get()->Write("dsp",LogNotice,"DSP result case %u window-ms %u blocks %u avg-us %u max-us %u over500 %u window-missing %u condition-missing %u native-active %u refused %u callbacks %u callback-max %u bad %u steals %u released %u held %u steal-refused %u budget-releases %u",case_,measured_ms_,w.blocks,w.blocks?unsigned(w.total_us/w.blocks):0,w.max_us,w.over500,window_missing_,last_missing_-case_missing_,engine.native_active_mask(),engine.native_refused_mask(),a.callbacks,a.max_us,a.bad_chunks,steal_end_.triggered-steal_base_.triggered,steal_end_.released-steal_base_.released,steal_end_.held-steal_base_.held,steal_end_.refused-steal_base_.refused,steal_end_.budget_releases-steal_base_.budget_releases);}
   ui.stop();engine.submit({groove::CommandType::Panic,0,0,0});++case_;window_=window_ms_=0;phase_=Prepare;return;
  }
  if(phase_==Restore){
   engine.dsp_profile().stop();ui.stop();engine.submit({groove::CommandType::DiagnosticTone,0,0,0});if(!engine.dsp_profile().quiescent())return;
   if(engine.stage_project(*original_,original_views_)){project=*original_;files.set_bindings(original_views_);ui.project_loaded();ui.set_mode(original_mode_);restore_generation_=engine.staged_generation();phase_=Restoring;}return;
  }
  if(phase_==Restoring && ui.visual().generation==restore_generation_){delete original_;delete candidate_;original_=candidate_=nullptr;phase_=Idle;CLogger::Get()->Write("dsp",LogNotice,"DSP suite revision %u completed aborted %u elapsed-ms %u total-missing %u restored 1",revision_,unsigned(aborted_),uint32_t(ms-suite_ms_),last_missing_-suite_missing_);}
 }
};
