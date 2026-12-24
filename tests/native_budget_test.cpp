#include "engine_registry.h"
#include <cassert>
int main(){using namespace groove;NativeBudget b;float values[15]{};
 values[0]=0;unsigned accepted=0;for(unsigned t=0;t<16;++t)accepted+=b.admit(t,engine_native_cost(Instrument::Texture,values));assert(accepted==9 && b.count()==9);
 values[0]=3;assert(!b.admit(0,engine_native_cost(Instrument::Texture,values)));assert(b.held(0) && b.count()==9);
 b.clear();assert(b.admit(0,engine_native_cost(Instrument::Texture,values)));assert(!b.admit(1,engine_native_cost(Instrument::Texture,values)));b.release(0);assert(b.admit(1,engine_native_cost(Instrument::Texture,values)));
 b.clear();values[0]=2;accepted=0;for(unsigned t=0;t<16;++t)accepted+=b.admit(t,engine_native_cost(Instrument::Texture,values));assert(accepted==13 && b.count()==13);
 b.clear();values[0]=1;accepted=0;for(unsigned t=0;t<16;++t)accepted+=b.admit(t,engine_native_cost(Instrument::Resonator,values));assert(accepted==9);
 assert(engine_descriptor(unsigned(Instrument::Texture))->runtime_cost.count==16);assert(engine_descriptor(unsigned(Instrument::Resonator))->runtime_cost.count==3);
 b.clear();values[0]=0;values[11]=1;accepted=0;for(unsigned t=0;t<16;++t)accepted+=b.admit(t,engine_native_cost(Instrument::Texture,values));assert(accepted==14 && b.count()==14);
 b.clear();values[0]=2;accepted=0;for(unsigned t=0;t<16;++t)accepted+=b.admit(t,engine_native_cost(Instrument::Resonator,values));assert(accepted==14 && b.count()==14);
 // A refused replacement and a repeated release must keep the other reservations intact.
 b.clear();
 assert(b.admit(0,{10,800}) && b.admit(1,{10,400}));
 assert(!b.admit(1,{10,401}) && !b.admit(16,{1,1}));
 assert(b.admit(0,{20,799}) && b.admit(1,{10,401}));
 b.release(0);b.release(0);b.release(16);
 assert(!b.admit(2,{10,800}) && b.admit(2,{10,799}));
 b.clear();assert(b.count()==0 && b.admit(15,{1,1200}));
 auto original=hardware::active_profile;
 hardware::set_active_profile(hardware::decode(0xd03115));
 assert(NativeBudget::average_limit_scaled()==300);
 hardware::publish_pi4_chimera_models(127);
 auto capacity=[&](Instrument instrument,unsigned model,unsigned quality){
  b.clear();values[0]=float(model);values[11]=float(quality);
  unsigned count=0;
  for(unsigned i=0;i<16;++i)count+=b.admit(i,engine_native_cost(instrument,values));
  return count;
 };
 assert(capacity(Instrument::Texture,0,0)==12);
 const auto stereo=engine_native_cost(Instrument::Texture,values);
 auto stable=[&](unsigned us=300){for(unsigned i=0;i<256;++i)b.observe(us,118);};
 stable(318);assert(!b.admit(12,stereo));
 stable();b.observe(490,118);assert(!b.admit(12,stereo));
 stable();b.observe(280,48);assert(!b.admit(12,stereo));
 stable();assert(!b.admit(12,{29,75,ElasticBank::Strings}));
 assert(b.admit(12,stereo) && !b.admit(13,stereo));
 for(unsigned t=13;t<16;++t){stable();assert(b.admit(t,stereo));}
 hardware::publish_pi4_chimera_models(0);
 b.release(15);stable();assert(!b.admit(15,stereo) && b.admit(0,stereo));
 hardware::publish_pi4_chimera_models(127);
 assert(capacity(Instrument::Texture,0,1)==16);
 assert(capacity(Instrument::Resonator,1,0)==12);
 const auto strings=engine_native_cost(Instrument::Resonator,values);
 assert(strings.burst_us*16==NativeBudget::burst_limit);
 for(unsigned t=12;t<16;++t){
  assert(!b.admit(t,strings));
  stable();assert(b.admit(t,strings));
 }
 assert(b.count()==16 && !b.admit(0,{29,76,ElasticBank::Strings}));
 assert(capacity(Instrument::Resonator,2,0)==15);
 b.clear();
 assert(b.admit(0,{200,600}) && b.admit(1,{150,600}));
 assert(!b.admit(1,{151,600}) && !b.admit(1,{150,601}));
 hardware::publish_pi4_chimera_models(0);
 assert(b.admit(0,{190,590}) && !b.admit(0,{191,590}));
 assert(!b.admit(2,{1,1}) && b.count()==2);
 b.release(1);
 assert(b.admit(2,{110,610}));
 hardware::set_active_profile(original);
}
