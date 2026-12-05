// Fixed host baseline. Timings are host-only, never a Pi deadline claim.
#include "engine.h"
#include "dsp_probe_workload.h"
#include "soundfont_fixture.h"
#include "update/sha256.h"
#include "../../platform/desktop/file_access.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include <filesystem>
#include <fstream>
using namespace groove;
// The pinned host audit uses ASan's allocator hooks. Only the render thread
// and only the callback interval count, so project staging and file I/O in
// the harness cannot obscure an allocation or free in a DSP path.
#if defined(__SANITIZE_ADDRESS__)
static thread_local bool in_callback;
static thread_local unsigned heap_events;
extern "C" void __sanitizer_malloc_hook(const volatile void*, size_t){
 if(in_callback)++heap_events;
}
extern "C" void __sanitizer_free_hook(const volatile void*){
 if(in_callback)++heap_events;
}
static bool verify_hooks(){
 void* (*volatile allocate)(size_t)=std::malloc;
 in_callback=true;
 void* p=allocate(32);
 std::free(p);
 in_callback=false;
 const bool ok=p && heap_events==2;
 heap_events=0;
 return ok;
}
#else
static bool in_callback;
static unsigned heap_events;
#endif
static uint64_t now(){return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static uint32_t stamp(){return uint32_t(now());}
static void digest(update::Sha256& h,char out[65]){uint8_t d[32];h.finish(d);for(unsigned i=0;i<32;++i)std::snprintf(out+2*i,3,"%02x",d[i]);}
// The default host board refuses a vocal tract. Exercise real notes and model
// changes separately from the baseline matrix, under the Pi 5 admission rules.
static bool audit_chimera(){
 const auto original=hardware::active_profile;
 hardware::set_active_profile(hardware::decode((1u<<23)|(5u<<20)|(0x17u<<4)));
 ChimeraGeometryWorker worker;
 auto engine=std::make_unique<Engine>();
 auto project=std::make_unique<ProjectState>();
 engine->set_chimera_geometry_helper(worker.context());
 for(unsigned model=0;model<7;++model){
  make_dsp_probe_project(*project,{DspCondition::Leaf,Instrument::Chimera,model,1,1});
  if(!engine->stage_project(*project))return false;
  double energy=0;
  unsigned tracts=0;
  for(unsigned block=0;block<256;++block){
   if(block==1){
    Command note{CommandType::MidiInput,0,60,0x90};note.scalar=100;
    if(!engine->submit(note))return false;
   }
   float pcm[48];
   in_callback=true;
   engine->render(pcm,24);
   in_callback=false;
   if(heap_events){
    std::fprintf(stderr,"CHIMERA model %u block %u: %u audio-thread heap operations\n",model,block,heap_events);
    return false;
   }
   worker.process_one();
   tracts=std::max(tracts,engine->active_tracts());
   for(float sample:pcm)energy+=double(sample)*sample;
  }
  if(tracts!=1 || !std::isfinite(energy) || energy<=0){
   std::fprintf(stderr,"CHIMERA model %u: tracts %u, energy %.9g\n",model,tracts,energy);
   return false;
  }
  std::printf("%s{\"model\":%u,\"tracts\":%u,\"energy\":%.12g}",model?",":"",model,tracts,energy);
 }
 hardware::set_active_profile(original);
 return true;
}
int main(int argc,char** argv){
 if(argc<2 || argc>3){return 2;}
 std::setvbuf(stdout,nullptr,_IONBF,0);
 std::filesystem::create_directories(argv[1]);
 std::filesystem::current_path(argv[1]);
#if defined(__SANITIZE_ADDRESS__)
 if(!verify_hooks()){std::fputs("Allocator hooks failed their control test\n",stderr);return 6;}
#endif
 DesktopFiles fs;const char* sf="fixture.sf2";if(!fs.write(sf,0,kSoundFontFixture,sizeof kSoundFontFixture,true))return 2;SoundFontCache fonts;WavView sfview;if(!fonts.load(fs,sf,sfview))return 3;
 std::printf("{\"revision\":1,\"rate\":48000,\"block_frames\":24,\"engine_count\":%u,\"engine_bytes\":%zu,\"slot_bytes\":%zu,\"engines\":[\n",instrument_count(),sizeof(Engine),sizeof(TrackInsertSlot));
 unsigned first=argc==3?unsigned(std::strtoul(argv[2],nullptr,10)):0;for(unsigned id=first;id<instrument_count();++id){auto p=std::make_unique<ProjectState>();make_dsp_probe_project(*p,{DspCondition::Leaf,Instrument(id),0,1,1});auto t=track_at(*p,0,0);t.length=7;t.root_note=60;p->clips[0].playing=true;if(Instrument(id)==Instrument::Texture)t.texture.values[12]=1;
  for(unsigned n=0;n<7;++n){auto& s=t.steps[n];s.enabled=n!=3;s.velocity=uint8_t(75+n*6);s.note=uint8_t(60+(n*5)%12);s.gate=uint16_t(n%2?48:96);}
  std::vector<uint8_t> sample(1024);for(unsigned n=0;n<512;++n){int16_t v=(n%128)<64?8192:-8192;sample[2*n]=uint8_t(v);sample[2*n+1]=uint8_t(uint16_t(v)>>8);}WavView views[kSampleAssets]{};views[0]={sample.data(),512,48000,1,16,1};views[4]=sfview;
  if(Instrument(id)==Instrument::DrumKit){t.kit.pads[0].sample[0]=0;t.kit.steps[0][0].enabled=true;t.kit.steps[0][0].velocity=100;}
  stmlib::Random::Seed(0x57313001);auto e=std::make_unique<Engine>();bool staged=e->stage_project(*p,views);if(!staged)return 4;e->dsp_profile().begin(stamp,e->staged_generation());e->submit({CommandType::Start,0,0,0});float pcm[48]{},input[48];for(unsigned n=0;n<48;++n)input[n]=float(int(n%9)-4)/32;
  update::Sha256 hash;double energy=0;uint64_t max_ns=0,total=0;for(unsigned n=0;n<2000;++n){uint64_t at=now();
   in_callback=true;
   e->render_ports(pcm,nullptr,input,24);
   in_callback=false;
   uint64_t elapsed=now()-at;
   if(heap_events){std::fprintf(stderr,"Engine %u block %u: %u heap operations in render_ports\n",id,n,heap_events);return 6;}
   total+=elapsed;if(elapsed>max_ns)max_ns=elapsed;hash.add(reinterpret_cast<uint8_t*>(pcm),sizeof pcm);for(float x:pcm){if(!std::isfinite(x))return 5;energy+=double(x)*x;}}
  char sum[65],path[32];digest(hash,sum);std::snprintf(path,sizeof path,"engine-%02u.sha256",id);
  std::ofstream output(path);output<<sum<<"\n";output.close();if(!output)return 2;
  e->dsp_profile().stop();e->render(pcm,0);const auto& counter=e->dsp_profile().counter(DspProfile::voice(id,0));
  auto* d=engine_descriptor(id);std::printf("%s{\"id\":%u,\"guid\":\"%s\",\"cost\":%u,\"declared_voice_capacity\":%u,\"parameters\":%u,\"active_frames\":%llu,\"voice_max24_us\":%.6f,\"max_host_ns\":%llu,\"total_host_ns\":%llu,\"energy\":%.12g,\"sha256\":\"%s\"}",id!=first?",\n":"",id,d->identity.guid,engine_voice_cost(Instrument(id),0),instrument_voice_limit(Instrument(id)),d->parameters.count,(unsigned long long)counter.frames,double(counter.max_voice_q16)*24/(65536*1000),(unsigned long long)max_ns,(unsigned long long)total,energy,sum);
 }
 std::printf("\n],\"fx\":[\n");
 for(unsigned type=0;type<kFxCount;++type){auto fx=std::make_unique<TrackInsertSlot>();std::vector<float> mod(TrackInsertSlot::kModFloats);fx->bind_modulation(mod.data());fx->init(48000);update::Sha256 hash;uint64_t max_ns=0,total=0;float in[48];for(unsigned n=0;n<48;++n)in[n]=float(int(n%13)-6)/16;
  for(unsigned n=0;n<2000;++n){float block[48];__builtin_memcpy(block,in,sizeof block);uint64_t at=now();
   in_callback=true;
   for(unsigned j=0;j<24;++j)fx->process(block[2*j],block[2*j+1],type,.7f,.4f,.75f,.12f,-.08f);
   in_callback=false;
   uint64_t elapsed=now()-at;
   if(heap_events){std::fprintf(stderr,"FX %u block %u: %u heap operations in process\n",type,n,heap_events);return 6;}
   total+=elapsed;if(elapsed>max_ns)max_ns=elapsed;hash.add(reinterpret_cast<uint8_t*>(block),sizeof block);}char sum[65];digest(hash,sum);std::printf("%s{\"type\":%u,\"guid\":\"%s\",\"cost\":%u,\"max_host_ns\":%llu,\"total_host_ns\":%llu,\"sha256\":\"%s\"}",type?",\n":"",type,fx_descriptor(type)->guid,fx_descriptor(type)->cost,(unsigned long long)max_ns,(unsigned long long)total,sum);
 }
 std::printf("\n],\"chimera_models\":[");
 if(!audit_chimera())return 6;
 std::printf("]}\n");return 0;
}
