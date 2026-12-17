#pragma once
#include <stdint.h>
#include <stddef.h>
#include "pcm_output.h"
namespace groove {
// Capture, stretch and autosampling all write the same 44-byte RIFF layout.
// Validate both 32-bit sizes before modifying a streamed capture's header.
namespace wav_detail {
inline bool header(uint8_t* out,uint32_t frames,uint32_t rate,uint16_t channels,bool floating){
 if(!out || !rate || (channels!=1 && channels!=2))return false;
 const uint32_t stride=channels*(floating?4u:2u);
 if(frames>(UINT32_MAX-36)/stride || rate>UINT32_MAX/stride)return false;
 const uint8_t initial[44]={
  'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
  uint8_t(floating?3:1),0,uint8_t(channels),0,0,0,0,0,0,0,0,0,
  uint8_t(stride),0,uint8_t(floating?32:16),0,'d','a','t','a',0,0,0,0
 };
 for(unsigned i=0;i<sizeof initial;++i)out[i]=initial[i];
 auto put32=[&](unsigned offset,uint32_t value){
  for(unsigned b=0;b<4;++b)out[offset+b]=uint8_t(value>>(b*8));
 };
 put32(4,36+frames*stride);
 put32(24,rate);
 put32(28,rate*stride);
 put32(40,frames*stride);
 return true;
}
}
inline bool wav_header_ch(uint8_t* header,uint32_t frames,uint32_t rate,uint16_t channels){
 return wav_detail::header(header,frames,rate,channels,false);
}
inline bool wav_header(uint8_t* header,uint32_t frames,uint32_t rate=48000){
 return wav_header_ch(header,frames,rate,2);
}
inline bool wav_header_float32(uint8_t* header,uint32_t frames,uint32_t rate){
 return wav_detail::header(header,frames,rate,2,true);
}
// Sink must expose write(bytes, count); all file I/O remains caller-owned.
template<class Sink> bool write_wav(Sink& sink,const float* stereo,uint32_t frames,uint32_t rate=48000) {
 if(!stereo){return false;}uint8_t header[44];if(!wav_header(header,frames,rate) || !sink.write(header,44))return false;
 uint8_t buffer[1024];uint32_t cursor=0;
 while(cursor<frames) { unsigned count=frames-cursor<256?frames-cursor:256;for(unsigned i=0;i<count*2;++i){uint16_t sample=uint16_t(pcm16(stereo[cursor*2+i]));buffer[i*2]=uint8_t(sample);buffer[i*2+1]=uint8_t(sample>>8);}if(!sink.write(buffer,count*4))return false;cursor+=count; }return true;
}
}
