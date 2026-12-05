#include "performance.h"
#include "project_codec.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>
#include <cstdio>
struct Sink{std::vector<uint8_t> bytes;bool write(const uint8_t* p,size_t n){bytes.insert(bytes.end(),p,p+n);return true;}};
struct Source{const std::vector<uint8_t>& bytes;size_t pos=0;bool read(uint8_t* p,size_t n){if(n>bytes.size()-pos)return false;for(size_t i=0;i<n;++i)p[i]=bytes[pos++];return true;}bool at_end()const{return pos==bytes.size();}};
// The reference routes a permanently silent track to group H, keeping its
// full processing path active even when track 1 leaves. Compare both buses.
static void check_empty_group(const groove::ProjectState& project,const groove::WavView* views){
 using namespace groove;
 auto sparse=std::make_unique<Engine>(8000),always=std::make_unique<Engine>(8000);
 assert(sparse->stage_project(project,views) && always->stage_project(project,views));
 float left[48],right[48],cue_a[48],cue_b[48];
 sparse->render(left,0);always->render(right,0);
 assert(sparse->submit({CommandType::Trigger,0,0,110}) && always->submit({CommandType::Trigger,0,0,110}));
 bool audible=false;
 for(unsigned block=0;block<250;++block){
  if(block==0 || block==22 || block==71 || block==105 || block==160 || block==178){
   Command change{CommandType::SetRouting,0,0,0};change.routing=project.routing;
   auto& group=change.routing.groups[7];
   group.members=(block==22 || block==71 || block==178)?1:0;
   group.gain=block<105?.27f:.73f;group.parallel=.48f;
   group.send[0]=.35f;group.send[1]=.15f;group.output=3;
   if(block==71 || block==105){group.insert_fx[0]=11;group.insert_fx[1]=.3f;}
   assert(sparse->submit(change));
   group.members|=1u<<15;
   assert(always->submit(change));
  }
  sparse->render_ports(left,cue_a,nullptr,24);always->render_ports(right,cue_b,nullptr,24);
  assert(!std::memcmp(left,right,sizeof left) && !std::memcmp(cue_a,cue_b,sizeof cue_a));
  for(float sample:cue_a)audible|=sample!=0;
 }
 assert(audible);
}
int main(){using namespace groove;
 auto p=std::make_unique<ProjectState>();make_empty_project(*p);p->tracks[0].instrument=Instrument::Sampler;
 // A full-scale resident waveform crosses the clipper threshold reliably at
 // 8 kHz, independently of changing drum models and factory levels.
 int16_t samples[1024];for(unsigned i=0;i<1024;++i)samples[i]=i%64<32?30000:-30000;
 WavView views[kSampleAssets]{};
 views[0]={reinterpret_cast<const uint8_t*>(samples),1024,8000,1,16,1};
 p->tracks[0].sample_slot=0;p->tracks[0].sample_loop=true;p->tracks[0].level=1;
 check_empty_group(*p,views);
 p->routing.groups[0].members=1;p->routing.groups[0].insert_fx[0]=15;p->routing.groups[0].insert_fx[1]=1;p->routing.groups[0].insert_fx[2]=.8f;
 assert(valid_routing(p->routing));Sink sink;assert(encode_project(sink,*p));auto restored=std::make_unique<ProjectState>();Source source{sink.bytes};assert(decode_project(source,*restored));assert(restored->routing.groups[0].insert_fx[0]==15 && restored->routing.groups[0].insert_fx[2]==.8f);
 auto dry=std::make_unique<Engine>(8000),wet=std::make_unique<Engine>(8000);auto plain=std::make_unique<ProjectState>(*p);plain->routing.groups[0].insert_fx[0]=0;assert(dry->stage_project(*plain,views) && wet->stage_project(*p,views));float out1[128],out2[128];dry->render(out1,0);wet->render(out2,0);assert(dry->submit({CommandType::Trigger,0,0,127}));assert(wet->submit({CommandType::Trigger,0,0,127}));float difference=0,energy=0;for(unsigned b=0;b<128;++b){dry->render(out1,64);wet->render(out2,64);for(unsigned i=0;i<128;++i){assert(std::isfinite(out2[i]));difference+=fabsf(out1[i]-out2[i]);energy+=fabsf(out1[i]);}}assert(energy>1 && difference>1);
 auto ui=std::make_unique<Performance>(*wet,*p);ui->set_mode(UiMode::Routing);assert(ui->soft_key(0) && ui->routing_fx_page());assert(ui->knob(1,-1000));assert(p->routing.groups[0].insert_fx[0]==14);assert(ui->knob(7,-1000) && !(p->routing.groups[0].members&1));assert(ui->knob(7,1000) && (p->routing.groups[0].members&1));assert(ui->encoder(1) && ui->group_cursor()==1);assert(ui->soft_key(0) && !ui->routing_fx_page());
 std::printf("group insert codec, audible route and UI passed (difference %.1f)\n",difference);
}
