#pragma once
#include <stdint.h>
namespace groove {
struct TransferView {
 bool wired=true,wifi_available=true;
 bool active=false,started=false,failed=false,usb=false;char ssid[40]{},address[80]{},discovery[80]{},code[16]{},status[80]{};
 bool station()const{return !usb && !wired;}
 unsigned transport_key()const{return wired?2u:1u;}
 bool can_select(unsigned key)const{
  return !usb && !started && !failed && (key==2 || (key==1 && wifi_available));
 }
 unsigned remaining=0;uint64_t received=0,length=0;
};
}
