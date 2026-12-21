#pragma once
#include <stdint.h>

namespace groove { namespace wlan {
// CYW43455 SDPCM, BCDC and station configuration. No packed pointer casts.
inline unsigned le16(const uint8_t* p){return p[0]+256u*p[1];}
inline uint32_t le32(const uint8_t* p){return le16(p)|(le16(p+2)<<16);}
inline void put16(uint8_t* p,unsigned x){p[0]=x;p[1]=x>>8;}
inline void put32(uint8_t* p,uint32_t x){put16(p,x);put16(p+2,x>>16);}
inline void erase(void* data,unsigned n){
 auto p=static_cast<volatile uint8_t*>(data);
 while(n--)*p++=0;
}
struct Station {
 uint8_t country[2]{},ssid[32]{},key[32]{};
 unsigned size=0;
 ~Station(){erase(key,sizeof key);}
 // Accept precisely the private configuration emitted by tools/update/wifi.py.
 bool parse(const uint8_t* p,unsigned n){
  unsigned i=0;
  auto expect=[&](const char* s){
   while(*s)if(i>=n || p[i++]!=uint8_t(*s++))return false;
   return true;
  };
  auto hex=[&](uint8_t& byte){
   byte=0;
   for(unsigned j=0;j<2;j++){
    if(i>=n)return false;
    unsigned c=p[i++];
    if(c>='0' && c<='9')c-='0';
    else if(c>='a' && c<='f')c-='a'-10;
    else return false;
    byte=16*byte+c;
   }
   return true;
  };
  size=0;
  if(!expect("country="))return false;
  for(auto& c:country){
   if(i>=n || p[i]<'A' || p[i]>'Z')return false;
   c=p[i++];
  }
  if(!expect("\nupdate_config=0\nnetwork={\n ssid="))return false;
  while(i<n && p[i]!='\n'){
   if(size==32 || !hex(ssid[size]))return false;
   ++size;
  }
  if(!size || !expect("\n psk="))return false;
  for(auto& b:key)if(!hex(b))return false;
  return expect("\n key_mgmt=WPA-PSK\n}\n") && i==n;
 }
};
// Convert a single board's key=value text into aligned, NUL-separated
// records with the chip's word-count trailer. The input and output may alias.
inline unsigned nvram(uint8_t* data,unsigned n,unsigned capacity){
 if(n>capacity || capacity<12 || capacity>65536)return 0;
 unsigned out=0;
 for(unsigned i=0;i<n;){
  unsigned start=i;
  while(i<n && data[i]!='\n')++i;
  unsigned end=i;
  if(i<n)++i;
  while(start<end && (data[start]==' ' || data[start]=='\t'))++start;
  for(unsigned k=start;k<end;k++)if(data[k]=='#' || data[k]=='\r'){end=k;break;}
  while(end>start && (data[end-1]==' ' || data[end-1]=='\t'))--end;
  if(end==start)continue;
  bool equal=false;
  for(unsigned k=start;k<end;k++){
   if(data[k]<32 || data[k]>126)return 0;
   if(data[k]=='=' && k>start)equal=true;
   data[out++]=data[k];
  }
  if(!equal || out>=capacity)return 0;
  data[out++]=0;
 }
 if(!out || out+8>capacity)return 0;
 unsigned length=(out+4)&~3u;
 while(out<length)data[out++]=0;
 put16(data+out,out/4);put16(data+out+2,~(out/4));
 return out+4;
}
inline void header(uint8_t* p,unsigned length,unsigned sequence,unsigned channel){
 put16(p,length);put16(p+2,~length);
 p[4]=sequence;p[5]=channel;p[6]=0;p[7]=12;put32(p+8,0);
}
struct Frame {
 unsigned length,offset,channel;
 bool parse(const uint8_t* p,unsigned capacity){
  if(capacity<12)return false;
  length=le16(p);offset=p[7];channel=p[5]&15;
  return length+le16(p+2)==65535 && length<=capacity && offset>=12 && offset<=length;
 }
 bool reply(const uint8_t* p,unsigned id,unsigned command,unsigned needed)const{
  return channel==0 && length-offset>=16 && needed<=length-offset-16 &&
         le32(p+offset)==command && le16(p+offset+10)==id &&
         !(p[offset+8]&1) && !le32(p+offset+12) && le32(p+offset+4)>=needed;
 }
 unsigned ethernet(const uint8_t* p,unsigned capacity)const{
  if(channel!=2 || length-offset<4 || p[offset]>>4!=2 || (p[offset+2]&15))return 0;
  unsigned start=offset+4+4*p[offset+3];
  return start+14<=length && length-start<=capacity ? start:0;
 }
};
}}
