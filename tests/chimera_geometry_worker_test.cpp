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
 std::printf("CHIMERA geometry: %u exact predictions adopted from %u submissions, PCM and display match synchronous render\n",adopted,submitted);
}
