#include "wlan_wire.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace groove::wlan;

int main(int argc,char** argv){
 uint8_t data[8192]{};
 Station station;
 if(argc==3){
  FILE* f=fopen(argv[1],"rb");assert(f);
  unsigned size=fread(data,1,sizeof data,f);fclose(f);
  assert(station.parse(data,size));erase(data,sizeof data);
  f=fopen(argv[2],"rb");assert(f);
  size=fread(data,1,sizeof data,f);fclose(f);
  assert(nvram(data,size,sizeof data));
 }
 const char text[]="country=JP\nupdate_config=0\nnetwork={\n ssid=007fff\n psk="
  "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\n key_mgmt=WPA-PSK\n}\n";
 memcpy(data,text,sizeof text);
 for(unsigned n=0;n<sizeof text-1;n++)assert(!station.parse(data,n));
 assert(station.parse(data,sizeof text-1) && station.size==3 && station.ssid[2]==255);
 for(unsigned i=0;i<32;i++)assert(station.key[i]==i);
 assert(!station.parse(data,sizeof text));
 data[8]='0';assert(!station.parse(data,sizeof text-1));
 const char board[]="# comment\r\nboard=abc # more\nx=2";
 memcpy(data,board,sizeof board);
 auto count=nvram(data,sizeof board-1,sizeof data);
 assert(count==20 && !memcmp(data,"board=abc\0x=2\0\0\0",16));
 assert(le16(data+16)==4 && le16(data+18)==65531);
 memset(data,'a',sizeof data);data[1]='=';
 assert(!nvram(data,sizeof data,sizeof data));
 Frame frame{};
 header(data,30,255,2);put32(data+12,32);
 assert(frame.parse(data,30) && frame.ethernet(data,14)==16);
 assert(!frame.ethernet(data,13));
 data[15]=255;assert(!frame.ethernet(data,1600));
 for(unsigned n=0;n<30;n++)assert(!frame.parse(data,n));
 data[7]=11;assert(!frame.parse(data,30));data[7]=31;assert(!frame.parse(data,30));
 data[7]=12;data[2]^=1;assert(!frame.parse(data,30));
 header(data,32,1,0);put32(data+12,262);put32(data+16,4);put32(data+20,7<<16);put32(data+24,0);
 assert(frame.parse(data,32) && frame.reply(data,7,262,4));
 assert(!frame.reply(data,7,262,5) && !frame.reply(data,8,262,4));
 data[20]=1;assert(!frame.reply(data,7,262,0));
 puts("Station configuration, board data and SDPCM bounds passed");
}
