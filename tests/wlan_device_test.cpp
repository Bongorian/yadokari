// Host-side card, clock and SDIO peer for the production station state machine.
#include "wlan_wire.h"
#include "station_recovery.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
#include <deque>
#include <array>
using boolean=bool;
constexpr bool TRUE=true,FALSE=false;
constexpr unsigned FRAME_BUFFER_SIZE=1600,FA_READ=1,FR_OK=0,PROPTAG_GET_MAC_ADDRESS=1;
using UINT=unsigned;
enum TNetDeviceType{NetDeviceTypeWLAN};
struct CMACAddress {void Set(const uint8_t* p){assert(p[0]==2);}};
struct TPropertyTagMACAddress{uint8_t Address[6]{};};
struct CBcmPropertyTags {bool GetTag(unsigned,void*,unsigned){return true;}};
static unsigned registeredDevices;
struct CNetDevice {
 virtual ~CNetDevice()=default;
 virtual TNetDeviceType GetType()=0;
 virtual const CMACAddress* GetMACAddress()const=0;
 virtual boolean IsLinkUp()=0;
 virtual boolean SetMulticastFilter(const uint8_t[][6])=0;
 virtual boolean IsSendFrameAdvisable()=0;
 virtual boolean SendFrame(const void*,unsigned)=0;
 virtual boolean ReceiveFrame(void*,unsigned*)=0;
 void AddNetDevice(){++registeredDevices;}
};
struct CTimer {
 static inline uint64_t now=0;
 static uint64_t GetClockTicks64(){return now;}
 static unsigned GetClockTicks(){return unsigned(now);}
 static void SimpleusDelay(unsigned n){now+=n;}
};
struct FIL {std::string bytes;unsigned pos=0;};
static unsigned f_open(FIL* f,const char* path,unsigned){
 std::string name(path);
 if(name=="DATA:/wpa_supplicant.conf")
  f->bytes="country=JP\nupdate_config=0\nnetwork={\n ssid=41\n psk="+std::string(64,'a')+"\n key_mgmt=WPA-PSK\n}\n";
 else if(name.find(".txt")!=std::string::npos)f->bytes="board=1\n";
 else f->bytes=std::string(1123,'x');
 return FR_OK;
}
static unsigned f_size(FIL* f){return f->bytes.size();}
static void f_close(FIL*){}
static unsigned f_read(FIL* f,uint8_t* p,unsigned n,unsigned* got){
 assert(f->pos+n<=f->bytes.size());memcpy(p,f->bytes.data()+f->pos,n);
 f->pos+=n;*got=n;return FR_OK;
}
namespace groove { namespace wlan {
struct Pi4Sdio {
 using Message=std::array<uint8_t,64>;
 static inline std::deque<Message> queue;
 static inline bool powered=false,failKey=false,joined=false;
 bool allmulti=false,single=false;
 bool start(){single=allmulti=false;powered=true;joined=false;queue.clear();return true;}
 bool stop(){powered=false;return true;}
 bool readWord(unsigned addr,unsigned& x){
  const unsigned rom[]={0x83e01,0,0x18002005,0x181020c5,0x81201,0,0x181010c5,0x82901,0,0x18003005,15};
  x=0;
  if(addr==0x18000000)x=0x4345;
  if(addr==0x180000fc)x=0x1810a000;
  if(addr>=0x1810a000 && addr<0x1810a000+sizeof rom)x=rom[(addr-0x1810a000)/4];
  if(addr==0x18002004)x=1;
  if(addr==0x18002044)x=95;
  if(addr==0x18003020 && !queue.empty())x=64;
  return true;
 }
 bool word(unsigned,unsigned){return true;}
 bool set(unsigned,unsigned,unsigned){return true;}
 bool ready(unsigned,unsigned,unsigned){return true;}
 bool memory(unsigned addr,uint8_t*,unsigned n,bool tx){
  assert(tx && !(n%4) && addr>=0x198000 && addr+n<=0x258000);return true;
 }
 bool fifo(uint8_t* p,unsigned n,bool tx){
  assert(powered);
  if(!tx){
   assert(n==64);
   if(queue.empty())memset(p,0,n);
   else{memcpy(p,queue.front().data(),n);queue.pop_front();}
   return true;
  }
  Frame f{};assert(f.parse(p,n));
  if(f.channel==2)return joined && p[12]==32;
  assert(!f.channel && f.length>=28);
  Message reply{};header(reply.data(),28,0,0);reply[9]=p[4]+4;
  memcpy(reply.data()+12,p+12,16);
  if(le32(p+12)==263 && f.length>=48 && !memcmp(p+28,"clmload",8)){
   const unsigned flags=le16(p+36);
   assert(flags==0x1002 || flags==0x1004);
   assert(le16(p+38)==2 && le32(p+40)==f.length-48);
  }
  if(le32(p+12)==268){
   assert(le16(p+28)==32 && p[32]==170);
   if(failKey)reply[20]|=1;
  }
  if(le32(p+12)==263 && f.length==41 && !memcmp(p+28,"allmulti",9))allmulti=le32(p+37)==1;
  if(le32(p+12)==263 && f.length==43 && !memcmp(p+28,"bus:txglom",11))single=le32(p+39)==0;
  if(le32(p+12)==26){assert(single && allmulti);joined=true;}
  queue.push_back(reply);return true;
 }
 static void event(unsigned type,unsigned status){
  Message e{};header(e.data(),52,0,1);e[9]=50;e[12]=32;
  e[28]=0x88;e[29]=0x6c;e[36]=16;e[37]=24;e[47]=type;e[51]=status;
  queue.push_back(e);
 }
};
}}
#include "station_body.h"
using namespace groove::wlan;
int main(){
 uint8_t data[1600]{};unsigned size=0;
 Cyw43455 failed;
 Pi4Sdio::failKey=true;
 assert(failed.start() && !Pi4Sdio::powered && !Pi4Sdio::joined && !registeredDevices);
 Pi4Sdio::failKey=false;
 Cyw43455 timed;
 assert(!timed.start() && !timed.IsLinkUp() && !timed.SendFrame(data,64));
 CTimer::now+=20000001;
 assert(!timed.ReceiveFrame(data,&size) && !timed.active() && !Pi4Sdio::powered);
 Cyw43455 device;
 assert(!device.start() && Pi4Sdio::joined && !device.IsLinkUp());
 Pi4Sdio::event(46,4);assert(!device.ReceiveFrame(data,&size) && !device.IsLinkUp());
 Pi4Sdio::event(46,6);assert(!device.ReceiveFrame(data,&size) && device.IsLinkUp());
 assert(device.SendFrame(data,42));
 Pi4Sdio::Message packet{};header(packet.data(),58,0,2);packet[12]=32;packet[16]=92;
 Pi4Sdio::queue.push_back(packet);
 assert(device.ReceiveFrame(data,&size) && data[0]==92 && size==42);
 const uint8_t groups[][6]={{1,0,94,0,0,1},{1,0,94,0,0,251},{}};
 assert(device.SetMulticastFilter(groups));
 memcpy(packet.data()+16,groups[1],6);
 Pi4Sdio::queue.push_back(packet);
 assert(device.ReceiveFrame(data,&size) && data[5]==251);
 assert(device.SetMulticastFilter(groups+2));
 Pi4Sdio::queue.push_back(packet);
 assert(!device.ReceiveFrame(data,&size));
 memset(packet.data()+16,255,6);
 Pi4Sdio::queue.push_back(packet);
 assert(device.ReceiveFrame(data,&size) && data[5]==255);
 Pi4Sdio::event(16,0);
 assert(!device.ReceiveFrame(data,&size) && !device.active() && !Pi4Sdio::powered);
 assert(!device.SendFrame(data,42));
 const unsigned registrations=registeredDevices;
 for(unsigned i=0;i<8;i++){
  assert(!device.start() && !device.IsLinkUp() && registeredDevices==registrations);
  Pi4Sdio::event(46,6);assert(!device.ReceiveFrame(data,&size) && device.IsLinkUp());
  assert(device.SendFrame(data,42));
  if(i%2){Pi4Sdio::event(16,0);assert(!device.ReceiveFrame(data,&size));}
  else assert(device.stop());
  assert(!device.active() && !Pi4Sdio::powered);
 }
 groove::StationRecovery link;
 using Action=groove::StationRecovery::Action;
 link.start(100);
 assert(link.poll(500,true,false)==Action::Waiting);
 assert(link.poll(700,true,true)==Action::Ready);
 assert(link.poll(800,false,false)==Action::Disconnect);
 assert(link.poll(2000799,false,false)==Action::Waiting);
 assert(link.poll(2000800,false,false)==Action::Retry);
 link.started(2100000);
 assert(link.poll(2200000,true,true)==Action::Ready);
 assert(link.poll(2300000,false,false)==Action::Disconnect);
 assert(link.poll(6300000,false,false)==Action::Retry);
 link.started(6400000);
 assert(link.poll(6500000,false,false)==Action::Failed);
 link.start(6600000);
 assert(link.poll(51600000,true,false)==Action::Disconnect);
 puts("Simulated SDIO peer: key rejection, timeout, authorization, multicast, frames and link loss passed");
}
