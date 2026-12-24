#include "chimera_voice.h"
#include <initializer_list>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace groove;

int main(){
 ChimeraGeometryWorker worker;
 assert(worker.context());
 ChimeraRestingShapes sync_shapes,parallel_shapes;
 ChimeraVoice reference,assisted;
 reference.init(sync_shapes);
 assisted.init(parallel_shapes);
 assert(reference.ready() && assisted.ready());
 assisted.set_geometry_helper(worker.context());
 float knobs[5]={.3f,.5f,.6f,.4f,.5f};
 uint32_t seed=13;
 for(unsigned body: {0u,2u,1u,3u,0u}){
  ChimeraState patch;
  if(body<3)patch.values[0]=float(body);
  else patch.values[ChimeraProgram-kChimeraMacroCount]=ChimeraBestiary;
  reference.stop();assisted.stop();
  reference.update_model(patch);assisted.update_model(patch);
  reference.trigger();assisted.trigger();
  for(unsigned block=0;block<420;++block){
   if(block%11==0)for(auto& knob:knobs){
    seed=seed*1664525u+1013904223u;
    knob=float(seed>>8)/16777216.f;
   }
   // A busy analysis core can miss entire geometry updates. Late results
   // must never move a subsequent note, even across creature/body changes.
   if(block%9<5)worker.process_one();
   for(unsigned i=0;i<24;++i){
    const bool gate=block<400;
    float a=reference.next(189.f,.8f,gate,knobs,&patch);
    float b=assisted.next(189.f,.8f,gate,knobs,&patch);
    assert(std::isfinite(a) && std::memcmp(&a,&b,sizeof a)==0);
   }
   if(block%32==0){
    ChimeraGeometry a{},b{};
    reference.geometry(a);assisted.geometry(b);
    assert(!std::memcmp(&a,&b,sizeof a));
   }
  }
 }
 unsigned submitted=0,adopted=0;
 yadokari_chimera_geometry_stats(worker.context(),&submitted,&adopted);
 assert(adopted>0 && adopted<submitted);
 // Move the performer controls throughout the prediction interval. A
 // late edit every control period must supersede the first forecast.
 for(unsigned model=0;model<7;++model){
  ChimeraState patch;
  if(model<3)patch.values[0]=float(model);
  else{
   patch.values[ChimeraProgram-kChimeraMacroCount]=ChimeraBestiary;
   patch.values[ChimeraSpecies-kChimeraMacroCount]=float(model-3);
  }
  reference.stop();assisted.stop();
  reference.update_model(patch);assisted.update_model(patch);
  assert(reference.model()==model && assisted.model()==model);
  reference.trigger();assisted.trigger();
  float targets[5]={.1f,.8f,.2f,.7f,.4f};
  unsigned before=adopted;
  double energy=0;
  for(unsigned block=0;block<192;++block){
   worker.process_one();
   if(block%4==3)for(float& k:targets)k=1.f-k;
   for(unsigned i=0;i<24;++i){
    ChimeraVoice::smooth(knobs,targets);
    float a=reference.next(189.f,.8f,true,knobs,&patch);
    float b=assisted.next(189.f,.8f,true,knobs,&patch,nullptr,0,0,-1,targets,24-i);
    assert(std::isfinite(a) && std::memcmp(&a,&b,sizeof a)==0);
    energy+=double(a)*a;
   }
  }
  assert(energy>0);
  yadokari_chimera_geometry_stats(worker.context(),&submitted,&adopted);
  assert(adopted-before==(model<3?47u:0u));
 }
 std::printf("CHIMERA geometry: %u exact predictions adopted from %u submissions, PCM and display match synchronous render\n",adopted,submitted);
}
