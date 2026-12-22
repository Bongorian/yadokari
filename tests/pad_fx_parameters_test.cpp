#include "kit_parameter_resolver.h"
#include "project_codec.h"
#include <cassert>
#include <cmath>
#include <memory>
#include <vector>
using namespace groove;
struct Buffer {std::vector<uint8_t> data;size_t pos=0;bool write(const uint8_t* p,size_t n){data.insert(data.end(),p,p+n);return true;}bool read(uint8_t* p,size_t n){if(pos+n>data.size())return false;for(size_t i=0;i<n;++i)p[i]=data[pos++];return true;}bool at_end()const{return pos==data.size();}};
// Compare all nine optimized pad outputs against independent scalar lookups.
static void check_pad_projection(){
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);
 constexpr unsigned t=3,pattern=2;
 auto source=track_at(*project,pattern,t);
 source.instrument=Instrument::DrumKit;
 for(unsigned pad=0;pad<16;++pad)for(unsigned i=0;i<9;++i){
  const auto id=uint16_t(i<4?320+4*pad+i:kit_mix_parameter_id(pad,i-4));
  const float base=i?.13f:2.f;
  assert(set_track_parameter(source,id,base));
  project->morph_a[t].values[morph_index(id)]=i==5?-.9f:i?.22f:1.f;
  project->morph_b[t].values[morph_index(id)]=i?.83f:4.f;
  auto& lane=source.automation[0];lane.enabled=true;lane.parameter=id;lane.length=2;lane.values[1]=.42f;
  ParameterLock track_locks[kLocks]{},scalar_hit[kLocks]{};
  auto& macro=project->macros[1];macro.routes[0]={true,id,1u<<t,0,1,LayerMode::Add};
  macro.value=.21f;
  ModRuntime mod{};
  for(unsigned flags=0;flags<256;++flags){
   project->morph_enabled=flags&1;project->morph_position=.34f;
   GestureOverlay gesture{};gesture.count=(flags>>2)&1;
   gesture.points[0]={0,id,.33f,t,pattern,GestureTarget::Parameter};
   gesture.morph_active=(flags&3)==3;gesture.morph=.8f;
   gesture.macro_active[1]=(flags&12)==12;gesture.macros[1]=.57f;
   macro.active=flags&8;track_locks[0]={id,.49f,bool(flags&16)};
   // Pan has no hit lock. Include all other hit locks, even with CONTROL ALL.
   uint8_t hit[9];for(auto& value:hit)value=255;
   if(i!=5 && (flags&32))hit[i]=i?88:3;
   scalar_hit[0]={id,i?float(hit[i])/127:float(hit[i]),hit[i]!=255};
   const bool running=flags&2,control_all=flags&64;
   const unsigned playing_pattern=(flags&128)?pattern+1:pattern;
   KitControlSources controls{track_locks,1,running,gesture,playing_pattern,control_all,id,.19f,mod};
   float fx[4],mix[5];resolve_kit_targets(*project,source,t,pad,controls,hit,fx,mix);
   for(unsigned j=0;j<9;++j){
    const auto lane_id=uint16_t(j<4?320+4*pad+j:kit_mix_parameter_id(pad,j-4));
    auto scalar=resolve_parameter(*project,source,t,lane_id,track_locks,1,control_all,id,.19f,
                                  nullptr,running,&gesture,playing_pattern,nullptr,scalar_hit,&mod);
    assert((j<4?fx[j]:mix[j-4])==scalar.value);
   }
  }
 }
}
int main(){
 check_pad_projection();
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);auto t=track_at(*p,0,0);t.instrument=Instrument::DrumKit;
 const uint16_t id=uint16_t(320+5*4+1);const unsigned i=parameter_index(id);
 assert(parameter_at(i)==id && i<kMorphParameters);
 assert(set_track_parameter(t,id,0.2f));assert(std::abs(parameter_base(*p,t,id)-0.2f)<0.0001f);
 assert(std::abs(clamp_parameter(id,0.35f)-0.35f)<0.0001f);
 p->morph_a[0].values[i]=0.2f;p->morph_b[0].values[i]=0.8f;p->morph_enabled=true;p->morph_position=0.5f;
 auto value=resolve_parameter(*p,t,0,id,nullptr,0);assert(std::abs(value.value-0.5f)<0.0001f && (value.sources&FromMorph));
 auto& macro=p->macros[0];macro.active=true;macro.value=0.25f;macro.routes[0]={true,id,1,0,1,LayerMode::Replace};
 value=resolve_parameter(*p,t,0,id,nullptr,0);assert(std::abs(value.value-0.25f)<0.0001f && (value.sources&FromMacro));
 ParameterLock locks[kLocks]{};locks[0]={id,0.7f,true};
 value=resolve_parameter(*p,t,0,id,locks,0);assert(std::abs(value.value-0.7f)<0.0001f && (value.sources&FromLock));
 ParameterLock pad_locks[kLocks]{};pad_locks[0]={id,0.9f,true};
 value=resolve_parameter(*p,t,0,id,locks,0,false,0,0,nullptr,true,nullptr,0,nullptr,pad_locks);assert(std::abs(value.value-0.9f)<0.0001f);
 value=resolve_parameter(*p,t,0,id,nullptr,0);assert(std::abs(value.value-0.25f)<0.0001f);
 t.kit.steps[5][7].fx_lock[1]=100;t.kit.steps[6][7].fx_lock[1]=42;
 Buffer bytes;assert(encode_project(bytes,*p));auto restored=std::make_unique<ProjectState>();assert(decode_project(bytes,*restored));
 assert(std::abs(restored->morph_b[0].values[i]-0.8f)<0.0001f && std::abs(track_at(*restored,0,0).kit.pads[5].insert_fx[1]-0.2f)<0.0001f);
 assert(track_at(*restored,0,0).kit.steps[5][7].fx_lock[1]==100 && track_at(*restored,0,0).kit.steps[6][7].fx_lock[1]==42);
}
