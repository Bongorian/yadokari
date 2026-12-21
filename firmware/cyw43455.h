#pragma once
#include "pi4_sdio.h"
#include <circle/netdevice.h>
#include <circle/util.h>
#include <fatfs/ff.h>

namespace groove { namespace wlan {
class BoardFile {
 FIL file{};
 bool opened=false;
public:
 unsigned size=0;
 bool open(const char* name,unsigned maximum){
  opened=f_open(&file,name,FA_READ)==FR_OK;
  if(!opened || !f_size(&file) || f_size(&file)>maximum)return false;
  size=f_size(&file);return true;
 }
 bool read(uint8_t* data,unsigned n){
  UINT got=0;
  return opened && f_read(&file,data,n,&got)==FR_OK && got==n;
 }
 ~BoardFile(){if(opened)f_close(&file);}
};

class Cyw43455 final:public CNetDevice {
 Pi4Sdio bus;
 CMACAddress mac;
 uint32_t arm=0,wrapper=0,radio=0,sd=0,ram=0;
 static constexpr unsigned ramBase=0x198000;
 uint8_t scratch[8192]{},packet[2048]{},rx[2112]{};
 uint8_t sequence=0,limit=1;
 uint16_t serial=0;
 bool online=false,drain=false;
 uint64_t nextPoll=0;
 const char* stage="WI-FI CONFIG MISSING";
 // The chip's component ROM supplies core and wrapper addresses.
 bool discover(){
  uint32_t id,rom;
  if(!bus.readWord(0x18000000,id) || (id&65535)!=0x4345 ||
     !bus.readWord(0x180000fc,rom) || (rom&0xffe00fff)!=0x18000000)return false;
  unsigned part=0;
  for(unsigned i=0;i<512;i++){
   uint32_t v;
   if(!bus.readWord(rom+4*i,v))return false;
   if((v&15)==15)break;
   if((v&15)==1){part=(v>>8)&4095;++i;continue;}
   if((v&15)!=5)continue;
   unsigned addr=v&~4095u;
   if((addr&0xffe00000)!=0x18000000)continue;
   if((v&192)==0){
    if(part==0x83e && !arm)arm=addr;
    if(part==0x829 && !sd)sd=addr;
   }else if(v&128){
    if(part==0x83e && !wrapper)wrapper=addr;
    if(part==0x812 && !radio)radio=addr;
   }
  }
  return arm && sd && wrapper && radio;
 }
 bool reset(unsigned core,unsigned hold,unsigned run,bool release){
  uint32_t value;
  if(!bus.readWord(core+0x800,value))return false;
  if(!(value&1)){
   if(!bus.word(core+0x408,hold|3) || !bus.readWord(core+0x408,value))return false;
   CTimer::SimpleusDelay(20);
   if(!bus.word(core+0x800,1))return false;
   CTimer::SimpleusDelay(40);
  }
  if(!bus.word(core+0x408,run|3))return false;
  if(!release)return true;
  for(unsigned i=0;i<50;i++){
   if(!bus.word(core+0x800,0) || !bus.readWord(core+0x800,value))return false;
   if(!(value&1))return bus.word(core+0x408,run|1);
   CTimer::SimpleusDelay(20);
  }
  return false;
 }
 bool load(){
  uint32_t cap;
  if(!reset(wrapper,0,32,true) || !reset(radio,12,4,false) || !bus.readWord(arm+4,cap))return false;
  unsigned banks=(cap&15)+((cap>>4)&15);
  for(unsigned i=0;i<banks;i++){
   unsigned info;
   if(!bus.word(arm+0x40,i) || !bus.readWord(arm+0x44,info))return false;
   ram+=((info&127)+1)*((info&512)?1024:8192);
  }
  if(ram<512*1024 || ram>2*1024*1024)return false;
  stage="WI-FI BOARD DATA FAILED";
  BoardFile board,image;
  if(!board.open("DATA:/FIRMWARE/brcmfmac43455-sdio.txt",sizeof scratch) || !board.read(scratch,board.size))return false;
  unsigned n=nvram(scratch,board.size,sizeof scratch);
  if(!n || !bus.memory(ramBase+ram-n,scratch,n,true))return false;
  stage="WI-FI IMAGE FAILED";
  if(!image.open("DATA:/FIRMWARE/brcmfmac43455-sdio.bin",ram-n) || image.size<4)return false;
  unsigned entry=0;
  for(unsigned pos=0;pos<image.size;){
   unsigned count=image.size-pos;
   if(count>sizeof scratch)count=sizeof scratch;
   if(!image.read(scratch,count))return false;
   if(!pos)entry=le32(scratch);
   unsigned bytes=(count+3)&~3u;
   memset(scratch+count,0,bytes-count);
   if(!bus.memory(ramBase+pos,scratch,bytes,true))return false;
   pos+=count;
  }
  stage="WI-FI CHIP BOOT FAILED";
  return bus.word(sd+32,~0u) && bus.word(0,entry) && reset(wrapper,32,0,true) &&
         bus.set(1,0x1000e,16) && bus.ready(1,0x1000e,128) && bus.set(1,0x1000e,2) &&
         bus.word(sd+0x48,4<<16) && bus.set(0,2,6) && bus.ready(0,3,4) &&
         bus.word(sd+0x24,0xf0) && bus.set(0,4,7);
 }
 static unsigned padded(unsigned n){return n>512?(n+511)&~511u:(n+3)&~3u;}
 bool send(unsigned length,unsigned channel){
  header(packet,length,sequence++,channel);
  memset(packet+length,0,padded(length)-length);
  return bus.fifo(packet,padded(length),true);
 }
 // Drain one packet at a time, consulting the mailbox only when needed.
 int receive(Frame& f){
  if(!drain){
   unsigned irq;
   if(!bus.readWord(sd+32,irq))return -1;
   irq&=0xf0;
   if(!irq)return 0;
   if(!bus.word(sd+32,irq))return -1;
   if(irq&128){
    unsigned mail;
    if(!bus.readWord(sd+0x4c,mail) || !bus.word(sd+0x40,2))return -1;
   }
   if(!(irq&64))return 0;
   drain=true;
  }
  if(!bus.fifo(rx,64,false))return -1;
  if(!le32(rx)){drain=false;return 0;}
  if(!f.parse(rx,2048))return -1;
  if(f.length>64 && !bus.fifo(rx+64,padded(f.length-64),false))return -1;
  limit=rx[9];
  return 1;
 }
 bool control(unsigned cmd,unsigned bytes,unsigned output=0){
  if(bytes>sizeof packet-28 || output>bytes)return false;
  put32(packet+12,cmd);put32(packet+16,bytes);
  put16(packet+20,output?0:2);put16(packet+22,++serial);put32(packet+24,0);
  if(!send(28+bytes,0))return false;
  auto start=CTimer::GetClockTicks();
  do{
   Frame f{};
   int result=receive(f);
   if(result<0)return false;
   if(!result){CTimer::SimpleusDelay(200);continue;}
   if(f.channel==1 && cmd==26)pollEvent(f);
   if(f.channel || f.length-f.offset<16 || le16(rx+f.offset+10)!=serial)continue;
   if(!f.reply(rx,serial,cmd,output))return false;
   if(output)memcpy(packet+28,rx+f.offset+16,output);
   return true;
  }while(unsigned(CTimer::GetClockTicks()-start)<1000000);
  return false;
 }
 bool number(unsigned cmd,unsigned v){put32(packet+28,v);return control(cmd,4);}
 bool variable(const char* name,const void* data,unsigned bytes){
  unsigned n=strlen(name)+1;
  if(n+bytes>sizeof packet-28)return false;
  memcpy(packet+28,name,n);memcpy(packet+28+n,data,bytes);
  return control(263,n+bytes);
 }
 bool option(const char* name,unsigned value){
  uint8_t b[4];put32(b,value);return variable(name,b,4);
 }
 bool region(const Station& cfg){
  BoardFile clm;
  if(!clm.open("DATA:/FIRMWARE/brcmfmac43455-sdio.clm_blob",256*1024))return false;
  for(unsigned pos=0;pos<clm.size;){
   unsigned n=clm.size-pos;
   if(n>1024)n=1024;
   // CLM download header version 1 occupies bits 15..12.
   put16(scratch,0x1000|(pos?0:2)|(pos+n==clm.size?4:0));
   put16(scratch+2,2);put32(scratch+4,n);put32(scratch+8,0);
   if(!clm.read(scratch+12,n) || !variable("clmload",scratch,n+12))return false;
   pos+=n;
  }
  uint8_t cc[12]={cfg.country[0],cfg.country[1],0,0,255,255,255,255,cfg.country[0],cfg.country[1]};
  return variable("country",cc,sizeof cc);
 }
 bool join(const Station& cfg){
  // Use a local address derived from this board, never the NVRAM placeholder.
  CBcmPropertyTags tags;
  TPropertyTagMACAddress address{};
  if(!tags.GetTag(PROPTAG_GET_MAC_ADDRESS,&address,sizeof address))return false;
  address.Address[0]=(address.Address[0]&0xfc)|2;
  if(!variable("cur_etheraddr",address.Address,6))return false;
  mac.Set(address.Address);
  stage="WI-FI REGION FAILED";
  if(!region(cfg))return false;
  stage="WI-FI WPA2 SETUP FAILED";
  uint8_t events[16]{};
  events[16/8]|=1; // link
  events[46/8]|=1<<6; // firmware supplicant
  // Receive individual SDPCM frames. Aggregated transfers can exceed the
  // bounded function-2 FIFO buffer during sustained TCP uploads.
  if(!option("bus:txglom",0))return false;
  if(!variable("event_msgs",events,sizeof events) || !option("roam_off",1) ||
     !number(2,0) || !option("allmulti",1) || !number(86,0) || !number(20,1) || !number(22,0) ||
     !number(134,4) || !number(165,128) || !option("sup_wpa",1))return false;
  memset(packet+28,0,68);put16(packet+28,32);memcpy(packet+32,cfg.key,32);
  bool keyed=control(268,68);
  erase(packet,sizeof packet);erase(rx,sizeof rx);
  if(!keyed)return false;
  stage="WI-FI JOIN FAILED";
  put32(packet+28,cfg.size);memcpy(packet+32,cfg.ssid,sizeof cfg.ssid);
  return control(26,36);
 }
 // Filter locally so IGMP joins never consume data or link events while
 // waiting for an SDIO control reply. Circle supplies eight group slots.
 uint8_t groups[8][6]{};
 unsigned groupCount=0;
 bool accepts(const uint8_t* dest)const{
  static constexpr uint8_t broadcast[6]={255,255,255,255,255,255};
  if(!(dest[0]&1) || !memcmp(dest,broadcast,6))return true;
  for(unsigned i=0;i<groupCount;++i)if(!memcmp(dest,groups[i],6))return true;
  return false;
 }
 bool running=false,registered=false;
 uint64_t deadline=0;
 void pollEvent(const Frame& f){
  if(f.length-f.offset<4)return;
  unsigned start=f.offset+4+4*rx[f.offset+3];
  if(start+36>f.length)return;
  const uint8_t* p=rx+start;
  if(p[12]!=0x88 || p[13]!=0x6c || p[19]!=0 || p[20]!=0x10 || p[21]!=0x18)return;
  auto be=[](const uint8_t* a){return (unsigned(a[0])<<24)|(a[1]<<16)|(a[2]<<8)|a[3];};
  if(be(p+28)==46){
   if(online && be(p+32)!=6){stop();return;}
   online=be(p+32)==6;
  }
  if(online && be(p+28)==16 && !(p[27]&1))stop();
 }
public:
 const char* start(){
  if(running)return nullptr;
  // The Circle device and multicast memberships survive a power cycle.
  // SDPCM credits, backplane discovery and pending FIFO state do not.
  if(!bus.stop())return "WI-FI POWER OFF FAILED";
  arm=wrapper=radio=sd=ram=0;
  sequence=0;limit=1;serial=0;online=drain=false;
  nextPoll=deadline=0;
  Station cfg;
  BoardFile file;
  if(!file.open("DATA:/wpa_supplicant.conf",512) || !file.read(scratch,file.size) || !cfg.parse(scratch,file.size)){
   erase(scratch,sizeof scratch);return "WI-FI CONFIG MISSING OR INVALID";
  }
  erase(scratch,sizeof scratch);
  stage="WI-FI SDIO FAILED";
  {
   BoardFile calibration,firmware,regulatory;
   if(!calibration.open("DATA:/FIRMWARE/brcmfmac43455-sdio.txt",sizeof scratch) ||
      !firmware.open("DATA:/FIRMWARE/brcmfmac43455-sdio.bin",2*1024*1024) ||
      !regulatory.open("DATA:/FIRMWARE/brcmfmac43455-sdio.clm_blob",256*1024))
    return "CHECK WI-FI FILES IN FIRMWARE";
  }
  if(!bus.start() || !discover() || !load() || !join(cfg)){
   stop();return stage;
  }
  running=true;
  deadline=CTimer::GetClockTicks64()+20000000;
  if(!registered){AddNetDevice();registered=true;}
  return nullptr;
 }
 bool stop(){
  running=online=false;
  erase(packet,sizeof packet);erase(rx,sizeof rx);
  return bus.stop();
 }
 bool active()const{return running;}
 TNetDeviceType GetType() override{return NetDeviceTypeWLAN;}
 const CMACAddress* GetMACAddress()const override{return &mac;}
 boolean SetMulticastFilter(const uint8_t list[][6]) override{
  unsigned count=0;
  while(count<sizeof groups/sizeof groups[0] && (list[count][0]&1))++count;
  memcpy(groups,list,count*6);
  groupCount=count;
  return TRUE;
 }
 boolean IsLinkUp() override{return online;}
 boolean IsSendFrameAdvisable() override{return online && uint8_t(limit-sequence)-1u<127;}
 boolean SendFrame(const void* p,unsigned n) override{
  if(!IsSendFrameAdvisable() || n<14 || n>FRAME_BUFFER_SIZE)return FALSE;
  put32(packet+12,0x20);memcpy(packet+16,p,n);
  if(send(n+16,2))return TRUE;
  stop();return FALSE;
 }
 boolean ReceiveFrame(void* p,unsigned* n) override{
  if(!running)return FALSE;
  auto now=CTimer::GetClockTicks64();
  if(!online && now>=deadline){stop();return FALSE;}
  if(now<nextPoll)return FALSE;
  Frame f{};
  int result=receive(f);
  if(result<0){stop();return FALSE;}
  if(!result){nextPoll=now+1000;return FALSE;}
  if(f.channel==1){pollEvent(f);return FALSE;}
  unsigned start=f.ethernet(rx,FRAME_BUFFER_SIZE-1);
  if(!online || !start)return FALSE;
  if(!accepts(rx+start))return FALSE;
  *n=f.length-start;memcpy(p,rx+start,*n);
  return TRUE;
 }
};
}}
