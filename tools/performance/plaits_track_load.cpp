#include "engine.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
int main(int argc,char** argv){
 const bool sustained=argc==2 && std::strcmp(argv[1],"--sustained")==0;
 if(argc!=1 && !sustained){std::fprintf(stderr,"Usage: %s [--sustained]\n",argv[0]);return 1;}
 using namespace groove;using Clock=std::chrono::steady_clock;
 for(unsigned n:{0u,1u,4u,8u,16u}){
  auto project=std::make_unique<ProjectState>();make_empty_project(*project);
  // Some of the mixed models decay into the silence gate within one
  // second. Model 0 keeps one voice active per track for the full run.
  for(unsigned t=0;t<n;++t){
   auto track=track_at(*project,0,t);
   track.instrument=Instrument::PlaitsMacro;
   track.plaits_model=sustained?0:uint8_t(t%24);
   track.level=0.03f;
  }
  auto engine=std::make_unique<Engine>();
  if(!engine->stage_project(*project))return 1;
  float out[12]{};
  engine->render(out,0);
  for(unsigned t=0;t<n;++t)if(!engine->submit({CommandType::Trigger,uint8_t(t),0,100}))return 2;
  unsigned minimum=n;
  std::vector<unsigned> times;times.reserve(8000);
  // Compare the complete stereo stream across builds without timing the hash.
  uint64_t hash=14695981039346656037ull;
  for(unsigned i=0;i<8000;++i){
   auto start=Clock::now();engine->render(out,6);auto end=Clock::now();
   times.push_back(unsigned(std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count()));
   unsigned active=0;
   for(unsigned t=0;t<n;++t)active+=engine->plaits_note_count(t)!=0;
   minimum=std::min(minimum,active);
   for(float sample:out){
    uint32_t bits;std::memcpy(&bits,&sample,sizeof bits);
    hash^=bits;hash*=1099511628211ull;
   }
  }
  // Include the cold block in the distribution, and also report it
  // separately so a slow first chord cannot hide behind a good median.
  const unsigned first=times.front();
  const unsigned later=*std::max_element(times.begin()+1,times.end());
  std::sort(times.begin(),times.end());unsigned over125=0;for(auto t:times)if(t>125000)++over125;
  std::printf("tracks=%u ns_p50=%u ns_p99=%u ns_max=%u over125us=%u/8000 hash=%016llx min_active=%u first_ns=%u later_max_ns=%u\n",
              n,times[4000],times[7920],times.back(),over125,static_cast<unsigned long long>(hash),minimum,first,later);
  if(sustained && minimum!=n)return 3;
 }
}
