#pragma once
#include <circle/bcm2835.h>
#include <circle/bcmpropertytags.h>
#include <circle/gpiopin.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/timer.h>
#include "../src/wlan_wire.h"

namespace groove { namespace wlan {
// Pi 4B: Arasan SDHCI (SD1, GPIO34..39). The SD card uses EMMC2.
// Polled PIO only. No shared DMA, IRQ handler or calls from the audio path.
class Pi4Sdio {
 static constexpr uintptr_t base=ARM_IO_BASE+0x300000;
 CGPIOPin pins[6];
 uint32_t window=~0u;
 bool powered=false,pinsAssigned=false;
 static unsigned reg(unsigned r){return read32(base+r);}
 static void write(unsigned r,uint32_t v){write32(base+r,v);}
 static bool wait(unsigned r,unsigned mask,unsigned value,unsigned us=100000){
  auto start=CTimer::GetClockTicks();
  do{if((reg(r)&mask)==value)return true;}while(unsigned(CTimer::GetClockTicks()-start)<us);
  return false;
 }
 static bool event(unsigned flag){
  auto start=CTimer::GetClockTicks();
  do{
   auto irq=reg(0x30);
   if(irq&0xffff8000)return false;
   if(irq&flag){write(0x30,flag);return true;}
  }while(unsigned(CTimer::GetClockTicks()-start)<100000);
  return false;
 }
 static bool clock(unsigned target){
  unsigned hz=CMachineInfo::Get()->GetClockRate(CLOCK_ID_EMMC);
  if(!hz || !wait(0x24,3,0))return false;
  unsigned div=(hz-1)/(2*target)+1;
  if(div>1023)return false;
  write(0x2c,0);
  unsigned control=(14<<16)|((div&255)<<8)|((div>>8)<<6)|1;
  write(0x2c,control);
  if(!wait(0x2c,2,2))return false;
  write(0x2c,control|4);
  CTimer::SimpleusDelay(1000);
  return true;
 }
 static bool command(unsigned cmd,unsigned arg,unsigned flags,unsigned& result){
  if(!wait(0x24,(flags&0x200000)?3:1,0))return false;
  write(0x30,~0u);write(8,arg);write(12,(cmd<<24)|flags);
  if(!event(1))return false;
  result=reg(0x10);
  return true;
 }
 static bool power(bool on){
  CBcmPropertyTags tags;
  TPropertyTagGPIOState gpio{};
  gpio.nGPIO=EXP_GPIO_BASE+1;gpio.nState=on;
  return tags.GetTag(PROPTAG_SET_SET_GPIO_STATE,&gpio,sizeof gpio,8);
 }
 static bool direct(unsigned fn,unsigned addr,uint8_t& data,bool tx){
  unsigned r;
  if(!command(52,(unsigned(tx)<<31)|(fn<<28)|(addr<<9)|(tx?data:0),0x1a0000,r) || (r&0xcb00))return false;
  data=r;return true;
 }
 static bool transfer(unsigned fn,unsigned addr,uint8_t* p,unsigned n,bool tx){
  if(!n || n%4 || n>2048 || (n>512 && (fn!=2 || n%512)))return false;
  unsigned blocks=n>512?n/512:1,bytes=n/blocks;
  unsigned arg=(unsigned(tx)<<31)|(fn<<28)|(fn==1?1<<26:0)|(addr<<9);
  arg|=blocks>1?(1<<27)|blocks:n&511;
  write(4,(blocks<<16)|bytes);
  unsigned r;
  if(!command(53,arg,0x3a0000|(tx?0:16)|(blocks>1?34:2),r) || (r&0xcb00))return false;
  for(unsigned b=0;b<blocks;b++){
   if(!event(tx?16:32))return false;
   for(unsigned j=0;j<bytes;j+=4,p+=4){
    if(tx)write(0x20,le32(p));else put32(p,reg(0x20));
   }
  }
  return event(2);
 }
 bool select(uint32_t address){
  uint32_t w=address&~32767u;
  if(w==window)return true;
  window=~0u;
  for(unsigned i=0;i<3;i++)if(!set(1,0x1000a+i,w>>(8+8*i)))return false;
  window=w;return true;
 }
public:
 static bool set(unsigned fn,unsigned addr,uint8_t value){return direct(fn,addr,value,true);}
 static bool get(unsigned fn,unsigned addr,uint8_t& value){return direct(fn,addr,value,false);}
 static bool ready(unsigned fn,unsigned addr,unsigned mask){
  auto start=CTimer::GetClockTicks();
  do{
   uint8_t v=0;
   if(!get(fn,addr,v))return false;
   if((v&mask)==mask)return true;
   CTimer::SimpleusDelay(500);
  }while(unsigned(CTimer::GetClockTicks()-start)<1000000);
  return false;
 }
 bool start(){
  if(CMachineInfo::Get()->GetMachineModel()!=MachineModel4B || !power(false))return false;
  CTimer::SimpleusDelay(20000);
  for(unsigned i=0;i<6;i++){
   if(!pinsAssigned)pins[i].AssignPin(34+i);
   pins[i].SetMode(GPIOModeAlternateFunction3);
   pins[i].SetPullMode(i?GPIOPullModeUp:GPIOPullModeOff);
  }
  pinsAssigned=true;window=~0u;powered=true;
  if(!power(true))return false;
  CTimer::SimpleusDelay(150000);
  write(0x2c,1<<24);
  if(!wait(0x2c,7<<24,0))return false;
  write(0x28,0xf00);write(0x38,0);write(0x34,0xffff01ff);
  if(!clock(400000))return false;
  unsigned r;
  if(!command(0,0,0,r) || !command(5,0,0x20000,r))return false;
  unsigned voltage=r&0x00ff8000;
  if(!voltage || ((r>>28)&7)<2)return false;
  for(unsigned i=0;i<100;i++){
   if(!command(5,voltage,0x20000,r))return false;
   if(r>>31)break;
   CTimer::SimpleusDelay(10000);
  }
  if(!(r>>31) || !command(3,0,0x1a0000,r) || !(r>>16) ||
     !command(7,r&0xffff0000,0x1b0000,r) || !wait(0x24,3,0))return false;
  if(!set(0,7,2))return false;
  write(0x28,reg(0x28)|2);
  return clock(25000000) && set(0,0x110,64) && set(0,0x111,0) &&
         set(0,0x210,0) && set(0,0x211,2) && set(0,2,2) && ready(0,3,2) &&
         set(1,0x1000e,0x28) && ready(1,0x1000e,0x40) && set(1,0x1000e,0x21) &&
         set(1,0x1000f,0);
 }
 bool stop(){
  if(!powered)return true;
  write(0x2c,0);
  if(!power(false))return false;
  powered=false;window=~0u;return true;
 }
 bool memory(uint32_t address,uint8_t* data,unsigned n,bool tx){
  while(n){
   unsigned low=address&32767,chunk=32768-low;
   // Function 1 byte-mode transfers stay within its 64-byte block size.
   if(chunk>64)chunk=64;
   if(chunk>n)chunk=n;
   if(!select(address) || !transfer(1,low|0x8000,data,chunk,tx))return false;
   data+=chunk;address+=chunk;n-=chunk;
  }
  return true;
 }
 bool readWord(uint32_t addr,uint32_t& v){
  uint8_t b[4];
  if(!memory(addr,b,4,false))return false;
  v=le32(b);return true;
 }
 bool word(uint32_t addr,uint32_t v){
  uint8_t b[4];put32(b,v);return memory(addr,b,4,true);
 }
 bool fifo(uint8_t* data,unsigned n,bool tx){
  return select(0x18000000) && transfer(2,0x8000,data,n,tx);
 }
};
}}
