#include "sample_stream.h"
#include "wav_writer.h"
#include "../platform/desktop/file_access.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <thread>
#include <atomic>
#include <unistd.h>
using namespace groove;
struct CountingFiles:DesktopFiles {
 std::atomic<bool> paused{false},entered{false};
 unsigned reads=0,revisions=0,begins=0,ends=0,leased_reads=0;bool leased=false;
 bool begin_read_session(const char*)override{assert(!leased);leased=true;++begins;return true;}
 void end_read_session()override{assert(leased);leased=false;++ends;}
 bool read(const char* path,uint64_t at,void* dst,unsigned n,unsigned& got)override{
  if(paused.load()){entered=true;while(paused.load())std::this_thread::yield();}
  ++reads;leased_reads+=leased;return DesktopFiles::read(path,at,dst,n,got);}
 bool revision(const char* path,FileRevision& r)override{++revisions;return DesktopFiles::revision(path,r);}
};
int main(){
 char path[]="/tmp/mk3-stream-cache-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
 CountingFiles fs;std::vector<uint8_t> wav(44+10000*4);assert(wav_header(wav.data(),10000,48000));assert(fs.write(path,0,wav.data(),wav.size(),true));
 SampleStream stream(fs);WavView v;assert(stream.open(path,v));fs.reads=fs.revisions=0;
 // This queues the next three pages, which are already resident. Servicing
 // those requests must not hit the filesystem or delay other streams/UI.
 float l,r;assert(v.reader->read_stereo(2047,l,r));stream.service();assert(!fs.reads && !fs.revisions && !fs.begins && !fs.ends);
 // A 95ms owner stall must be covered by requests made at page entry,
 // rather than waiting until only 256 frames remain. Exercise every DSP API.
 wav.resize(44+30000*4);assert(wav_header(wav.data(),30000,48000));assert(fs.write(path,0,wav.data(),wav.size(),true));
 for(unsigned api=0;api<3;++api){SampleStream ahead(fs);WavView av;assert(ahead.open(path,av));
  auto read=[&](unsigned frame){float a=0,b=0;if(api==0)return av.reader->read_frame(frame,0,a);if(api==1)return av.reader->read_stereo(frame,a,b);return av.reader->read_block(frame,0,&a,1)==1;};
  assert(read(6144));unsigned begins=fs.begins,ends=fs.ends,leased=fs.leased_reads;ahead.service();assert(fs.begins==begins+1 && fs.ends==ends+1 && fs.leased_reads>leased && !fs.leased);
  for(unsigned frame=6144;frame<6144+4560;++frame)assert(read(frame));
  assert(ahead.underruns()==0);
 }
 // A seek must outrank queued read-ahead, without touching storage in DSP.
 SampleStream seek(fs);WavView sv;assert(seek.open(path,sv));
 const auto before=fs.reads;
 assert(sv.reader->read_stereo(6144,l,r));
 assert(!sv.reader->read_stereo(20480,l,r) && fs.reads==before);
 assert(seek.service(0)==0 && fs.reads==before);
 assert(seek.service(1)==1 && fs.reads==before+1);
 assert(sv.reader->read_stereo(20480,l,r) && fs.reads==before+1);
 // A slow read must never remove the old PCM slot early. Fill the ring so
 // the next replacement would evict page zero in the old implementation.
 {
  SampleStream full(fs);WavView view;assert(full.open(path,view));
  assert(view.reader->read_frame(6144,0,l));
  full.service();
  assert(!view.reader->read_frame(20480,0,l));
  fs.paused=true;
  std::thread disk([&]{assert(full.service(1)==1);});
  while(!fs.entered.load())std::this_thread::yield();
  float window[32];
  for(unsigned i=0;i<4096;++i)assert(view.reader->read_block(0,0,window,32)==32);
  fs.paused=false;
  disk.join();
  assert(view.reader->read_frame(20480,0,l));
  assert(full.underruns()==1);
 }
 // A demand on a later voice precedes speculative I/O from the first.
 {
  SampleStream a(fs),b(fs);WavView va,vb;
  assert(a.open(path,va) && b.open(path,vb));
  assert(va.reader->read_stereo(6144,l,r));
  assert(!vb.reader->read_stereo(20480,l,r));
  SampleStreamPump pump;
  const auto count=fs.reads;
  auto lookup=[&](unsigned i){return i?&b:&a;};
  assert(pump.run(2,lookup,[&]{return fs.reads!=count;})==1);
  assert(!a.counters().failures && vb.reader->read_stereo(20480,l,r));
  assert(a.counters().reads==5);
  assert(pump.run(2,lookup,[]{return false;})<=8);
  assert(va.reader->read_stereo(8192,l,r));
 }
 // Cover a recording write stall and a full transport restart, including
 // the interval before the profiling window begins on hardware.
 {
  constexpr unsigned frames=2048*256;
  wav.resize(44+frames*4);assert(wav_header(wav.data(),frames,48000));
  for(unsigned i=0;i<frames;++i)wav[44+i*4+1]=uint8_t((i/2048)%100);
  assert(fs.write(path,0,wav.data(),wav.size(),true));
  SampleStream large(fs);WavView view;assert(large.open(path,view));
  auto play=[&](unsigned start,unsigned count){
   auto reads=fs.reads;
   for(unsigned frame=start;frame<start+count;++frame){
    assert(view.reader->read_stereo(frame,l,r));
    assert(l==float((frame/2048)%100)/128 && r==0);
   }
   assert(fs.reads==reads);
  };
  for(unsigned pass=0;pass<2;++pass){
   play(0,48000);
   for(unsigned page=23;page<100;++page){
    play(page*2048,2048);
    for(unsigned turn=0;turn<12;++turn)assert(large.service(3)<=3);
   }
   play(100*2048,48000);
  }
  assert(!large.underruns());
  // Recorder reservation can block the storage owner before any read.
  // Cover 3.2 seconds from a cold start, another 1.536 seconds during
  // playback, then repeat from the pinned start after the cache rotates.
  {
   SampleStream* channels[4]{};
   WavView inputs[4]{};
   for(unsigned t=0;t<4;++t){
    channels[t]=new SampleStream(fs);
    assert(channels[t]->open(path,inputs[t]));
   }
   SampleStreamPump pump;
   const auto before=fs.reads;
   for(unsigned pass=0;pass<2;++pass){
    for(unsigned page=0;page<240;++page){
     const auto reads=fs.reads;
     for(auto& input:inputs){
      for(unsigned offset:{0u,2047u}){
       assert(input.reader->read_stereo(page*2048+offset,l,r));
       assert(l==float(page%100)/128 && r==0);
      }
     }
     assert(fs.reads==reads);
     if(page<74 || (page>=134 && page<170))continue;
     for(unsigned turn=0;turn<4;++turn)
      assert(pump.run(4,[&](unsigned i){return channels[i];},[]{return false;})<=8);
    }
   }
   for(auto* stream:channels){assert(!stream->underruns());delete stream;}
   assert(fs.reads-before<4*2*100);
  }
  allocation_admission_hook=[](size_t,unsigned,size_t){return false;};
  SampleStream small(fs);assert(small.open(path,view));
  allocation_admission_hook=nullptr;
  assert(small.counters().reads==5);
  play(0,8192);
  assert(!view.reader->read_stereo(8192,l,r));
  assert(small.service(1)==1);
  play(8192,1);
 }
 // The optimization must not disable revision invalidation for old voices.
 uint8_t changed=1;assert(fs.write(path,wav.size()-1,&changed,1,false));assert(!stream.current());assert(!v.reader->read_stereo(0,l,r));assert(stream.underruns()==1);
 assert(fs.remove(path));std::puts("stream cache: resident prefetch has no file I/O; modified source invalidates voice");
}
