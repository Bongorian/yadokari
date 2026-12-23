#include "performance.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>
static void check_group_morph_replacement(){
 using namespace groove;
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 auto e=std::make_unique<Engine>(8000);
 for(unsigned t=0;t<kTracks;++t){
  capture_parameter_snapshot(p->morph_a[t],*p,t);p->morph_b[t]=p->morph_a[t];
 }
 p->morph_enabled=true;p->morph_position=.5f;
 float audio[128]{};
 for(float value:{.25f,.75f,.75f}){
  for(unsigned i=0;i<8;++i){
   auto row=morph_index(group_parallel_id(i));
   p->morph_a[0].values[row]=value;p->morph_b[0].values[row]=.5f;
  }
  assert(e->stage_project(*p));e->render(audio,64);
  for(unsigned i=0;i<8;++i)assert(e->group_effect_target(i,10)==(value+.5f)*.5f);
  for(float position:{0.f,.75f,1.f,.5f}){
   Command move{CommandType::SetMorph,0,0,0};move.scalar=position;
   assert(e->submit(move));e->render(audio,64);e->render(audio,64);
   for(unsigned i=0;i<8;++i)
    assert(e->group_effect_target(i,10)==value+(.5f-value)*position);
  }
 }
}
static void check_shared_sources(){
 using namespace groove;
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 for(unsigned t=0;t<16;++t){
  auto track=track_at(*project,0,t);track.length=1;track.steps[0].enabled=true;
  capture_parameter_snapshot(project->morph_a[t],*project,t);project->morph_b[t]=project->morph_a[t];
 }
 project->morph_enabled=true;project->morph_position=.25f;
 project->morph_a[0].values[morph_index(64)]=.18f;project->morph_b[0].values[morph_index(64)]=.78f;
 // Automation on a different track loses to a macro. Equal locks choose the lowest track.
 auto lane=track_at(*project,0,1);
 lane.automation[0].enabled=true;lane.automation[0].length=1;lane.automation[0].parameter=65;for(auto& v:lane.automation[0].values)v=.19f;
 auto& macro=project->macros[0];macro.active=true;macro.value=.33f;
 macro.routes[0]={true,65,uint16_t(1u<<8),0,.95f,LayerMode::Replace};
 track_at(*project,0,5).steps[0].locks[0]={67,.41f,true};
 track_at(*project,0,9).steps[0].locks[0]={67,.83f,true};
 // Group sends, parallel amount and performance FX also arbitrate across tracks.
 auto& send_lane=track_at(*project,0,15).automation[1];
 send_lane=lane.automation[0];send_lane.parameter=448;
 track_at(*project,0,7).steps[0].locks[1]={448,.52f,true};
 track_at(*project,0,12).steps[0].locks[1]={448,.73f,true};
 macro.routes[1]={true,385,uint16_t(1u<<15),0,.88f,LayerMode::Replace};
 macro.routes[2]={true,473,uint16_t((1u<<6)|(1u<<11)),.1f,.7f,LayerMode::Replace};
 // A later route can add a lower-numbered winner. Preserve the winning
 // track's automation and both macro operations in their original order.
 macro.routes[3]={true,385,uint16_t((1u<<4)|(1u<<12)),.05f,.2f,LayerMode::Add};
 macro.routes[4]={true,385,0xffff,.25f,.85f,LayerMode::Multiply};
 auto& base=track_at(*project,0,0).automation[1];
 base=lane.automation[0];base.parameter=385;
 // A dynamic source has no modulation context on a shared bus. It must
 // not displace an active automation lane on another track.
 macro.routes[5]={true,464,0xffff,0,1,LayerMode::Replace};
 macro.routes[5].source=ModSource::Envelope;
 auto& parallel=track_at(*project,0,13).automation[1];
 parallel=lane.automation[0];parallel.parameter=464;
 macro.routes[6]={true,67,0xffff,.2f,.5f,LayerMode::Add};
 const uint16_t watched[]={385,448,464,472,473};
 auto engine=std::make_unique<Engine>(8000);
 for(unsigned i=0;i<5;++i)engine->visual_control(i,14,watched[i]);
 assert(engine->stage_project(*project));float pcm[128];engine->render(pcm,0);
 assert(engine->submit({CommandType::Start,0,0,0}));
 const uint16_t phases[]={0,67,448,473,0};
 for(const auto control_id:phases){
  const bool control=control_id!=0;
  Command cmd{CommandType::SetControlAll,0,0,uint16_t(control)};cmd.parameter=control_id;cmd.scalar=.11f;
  assert(engine->submit(cmd));
  AudioVisualFrame frame{},last{};bool seen=false;
  for(unsigned n=0;n<80;++n){engine->render(pcm,64);while(engine->pop_visual(frame)){last=frame;seen=true;}}
  assert(seen);
  for(unsigned i=0;i<18;++i){
   const uint16_t id=i<13?uint16_t(64+i):watched[i-13];float expected=parameter_base(*project,track_at(*project,0,0),id);
   ControlOrigin origin{};unsigned best=0;
   for(unsigned t=0;t<16;++t){
    const auto tr=track_at(*project,0,t);
    const auto v=resolve_parameter(*project,tr,t,id,tr.steps[0].locks,0,control,control_id,.11f);
    const unsigned precedence[]={FromMorph,FromAutomation,FromGesture,FromMacro,FromLock,FromControlAll};
    unsigned rank=0;for(unsigned k=0;k<6;++k)if(v.sources&precedence[k])rank=k+1;
    if(rank>best){best=rank;expected=v.value;origin={uint8_t(v.sources),0,uint8_t(t)};}
   }
   if(i>=13)assert(last.controls_target[i-13]==((14u<<16)|id));
   const auto actual_origin=i<13?last.effects_origin[i]:last.controls_origin[i-13];
   const float actual_value=i<13?last.effects[i]:last.controls_value[i-13];
   assert(actual_origin.key()==origin.key());
   assert(fabsf(actual_value-expected)<.001f*(1+fabsf(expected)));
  }
 }
}
// A silent drum column can change only a bus lock, or release one,
// while the channel strip remains cached across the whole pattern.
static void check_kit_bus_locks(){
 using namespace groove;
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);
 auto e=std::make_unique<Engine>(8000);
 p->tempo=300;p->routing.groups[0].parallel=.125f;
 auto tr=track_at(*p,0,0);
 tr.instrument=Instrument::DrumKit;tr.length=4;
 for(unsigned i:{1u,2u}){
  auto& lock=tr.steps[i].locks[0];
  lock.enabled=true;lock.id=group_parallel_id(0);lock.value=i*.25f;
 }
 assert(e->stage_project(*p));
 assert(e->submit({CommandType::Start,0,0,0}));
 float pcm[800]{};
 for(unsigned cycle=0;cycle<2;++cycle)
  for(float expected:{.125f,.25f,.5f,.125f}){
   e->render(pcm,400);
   assert(e->group_effect_target(0,10)==expected);
  }
}
int main(){check_kit_bus_locks();check_group_morph_replacement();check_shared_sources();using namespace groove;auto p=std::make_unique<ProjectState>();make_empty_project(*p);p->routing.groups[0].members=1;p->routing.groups[0].insert_fx[0]=1;p->routing.groups[0].insert_fx[1]=.2f;p->morph_enabled=true;p->morph_position=.5f;for(unsigned t=0;t<16;++t){p->morph_a[t].values[morph_index(385)]=.2f;p->morph_b[t].values[morph_index(385)]=.8f;}auto track=track_at(*p,0,0);track.steps[0].enabled=true;track.steps[0].locks[0]={385,.3f,true};track.steps[1].enabled=true;
 auto e=std::make_unique<Engine>(8000);float audio[128];assert(e->stage_project(*p));e->render(audio,0);e->render(audio,64);assert(fabsf(e->group_effect_target(0,1)-.5f)<.001f);e->visual_control(0,4,385);assert(e->submit({CommandType::Start,0,0,0}));e->render(audio,64);assert(fabsf(e->group_effect_target(0,1)-.3f)<.001f);bool saw_shared_lock=false;AudioVisualFrame visual;
 for(unsigned i=0;i<18;++i){
  e->render(audio,64);
  while(e->pop_visual(visual))if(visual.controls_target[0]==((4u<<16)|385u) && (visual.controls_origin[0].sources&FromLock)){
   assert(visual.controls_origin[0].track==0 && visual.controls_origin[0].step==0 && fabsf(visual.controls_value[0]-.3f)<.001f);
   saw_shared_lock=true;
  }
 }
 assert(saw_shared_lock);assert(fabsf(e->group_effect_target(0,1)-.5f)<.001f);auto ui=std::make_unique<Performance>(*e,*p);ui->set_mode(UiMode::Routing);assert(ui->soft_key(0));ui->set_shift(true);assert(ui->pad(15,0x10,3500));assert(ui->pad(15,0x20,0));assert(ui->selected_step()==3);assert(ui->knob(3,1000));bool found=false;for(const auto& lock:track_at(*p,0,0).steps[3].locks)if(lock.enabled && lock.id==386)found=true;assert(found);ui->set_shift(false);assert(ui->knob(2,1000));assert(p->routing.groups[0].insert_fx[1]>.2f);assert(ui->set_parameter(group_fx_id(0,0),0));assert(ui->soft_key(1) && ui->group_fx_slot()==1);assert(ui->knob(1,1000));assert(p->routing.groups[0].insert_fx[4]==19);ui->set_shift(true);assert(ui->soft_key(5));assert(p->routing.groups[0].insert_fx[0]==19 && p->routing.groups[0].insert_fx[4]==0);ui->set_shift(false);e->render(audio,64);assert(e->group_effect_target(0,0)==19 && e->group_effect_target(0,4)==0);assert(ui->undo());assert(p->routing.groups[0].insert_fx[0]==0 && p->routing.groups[0].insert_fx[4]==19);e->render(audio,64);assert(e->group_effect_target(0,0)==0 && e->group_effect_target(0,4)==19);puts("group FX engine morph, step lock, restore and UI passed");}
