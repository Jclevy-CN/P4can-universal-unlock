"""Host-only tests for fail-closed door hazard configuration and cancellation."""
from pathlib import Path
import os, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
code = r'''
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
struct String : std::string {
 using std::string::string;
 String(unsigned n):std::string(std::to_string(n)){}
 String(unsigned long n):std::string(std::to_string(n)){}
 bool equalsIgnoreCase(const char *s) const {
  if(length()!=strlen(s))return false;
  for(size_t i=0;i<length();++i)if(tolower(at(i))!=tolower(s[i]))return false;
  return true;
 }
};
struct Server {
 std::map<std::string,String> args; int status=0; String body;
 bool hasArg(const char *s){return args.count(s)!=0;}
 String arg(const char*s){return args.at(s);}
 void send(int code,const char*,const String &s){status=code;body=s;}
}server;
std::map<std::string,std::vector<uint8_t>> nvs;
bool writeOk=true,readOk=true;
struct Preferences {
 bool begin(const char*,bool){return true;}
 bool isKey(const char*k){return nvs.count(k)!=0;}
 size_t getBytesLength(const char*k){return nvs.count(k)?nvs[k].size():0;}
 size_t getBytes(const char*k,void*d,size_t n){
  if(!readOk || getBytesLength(k)!=n)return 0;
  memcpy(d,nvs[k].data(),n);return n;
 }
 size_t putBytes(const char*k,const void*d,size_t n){
  if(!writeOk)return 0;
  auto p=static_cast<const uint8_t*>(d);nvs[k]={p,p+n};return n;
 }
 void end(){}
};
bool vehicleProfileSetupMode=false,vehicleProfileNvsError=false,profile=true,
     canTxAdministrativeHold=false,passive=false,park=false,busReady=true,locked=false;
bool activeProfileBodyControlsSupported(){return profile;}
bool canUsbPassive(){return passive;}
bool p4CanParkTxBlocked(){return park;}
bool p4CanAllRunning(){return busReady;}
using portMUX_TYPE=int;
#define portMUX_INITIALIZER_UNLOCKED 0
void portENTER_CRITICAL(int *m){assert(!*m);*m=1;}
void portEXIT_CRITICAL(int *m){assert(*m);*m=0;}
int canTxBarrierMutex=1,pdTRUE=1;
#define pdMS_TO_TICKS(x) (x)
int xSemaphoreTake(int,unsigned){if(locked)return 0;locked=true;return 1;}
void xSemaphoreGive(int){assert(locked);locked=false;}
struct {uint32_t epoch=1;} canTxBarrierState;
uint32_t clk=2000;
uint32_t millis(){return clk;}
#define P4CAN_SERIAL_PRINTF(...) ((void)0)
#define P4CAN_SERIAL_PRINTLN(...) ((void)0)
using esp_err_t=int;
constexpr int ESP_OK=0;
constexpr uint8_t P4_BODY=0;
struct CanFrame{uint32_t can_id;uint8_t bus,can_dlc,data[8];};
unsigned sends=0;
int p4CanSendFrame(const CanFrame*){assert(locked);++sends;return ESP_OK;}
#include "door_hazard.h"
void observe(uint16_t id,uint8_t b,uint32_t epoch=1){
 uint8_t d[8]={b};doorHazardObserve(P4_BODY,id,d,8,clk,epoch);
}
void closed(){
 observe(doorhazard::ID_DOOR_L,0x22);doorHazardTick(clk);
 observe(doorhazard::ID_DOOR_R,0x22);doorHazardTick(clk);
 observe(doorhazard::ID_LIGHTING,0);doorHazardTick(clk);
 assert(doorHzRt.baselineClosed);
}
int main(){
 doorHazardConfigLoad();assert(!doorHzCfg.enabled);
 nvs["cfg_v1"]={1,15};doorHazardConfigLoad();assert(!doorHzCfg.enabled&&doorHzCfg.doors==15);assert(!nvs.count("cfg_v2"));
 nvs["cfg_v2"]={1,15,0,0};doorHazardConfigLoad();assert(doorHzCfg.enabled);
 nvs["cfg_v2"]={1,0,0,0};doorHazardConfigLoad();assert(!doorHzCfg.enabled);
 nvs["cfg_v2"]={1,15,0,0};readOk=false;doorHazardConfigLoad();assert(!doorHzCfg.enabled);readOk=true;
 server.args={{"enabled","1"},{"doors","junk"}};httpDoorHazardUpdate();assert(server.status==400);
 server.args={{"enabled","1"},{"doors","0"}};httpDoorHazardUpdate();assert(server.status==400);
 server.args={{"hold","5abc"}};httpDoorHazardUpdate();assert(server.status==400);
 server.args={{"enabled","1"}};writeOk=false;httpDoorHazardUpdate();assert(server.status==503&&!doorHzCfg.enabled);writeOk=true;
 profile=false;httpDoorHazardUpdate();assert(server.status==409);
 httpDoorHazardStats();assert(server.body.find("\"supported\":false")!=std::string::npos);
 profile=true;httpDoorHazardUpdate();assert(server.status==200&&doorHzCfg.enabled);
 // Incomplete and stale observations cannot authorize a toggle.
 observe(doorhazard::ID_DOOR_L,0x21);doorHazardTick(clk);
 observe(doorhazard::ID_LIGHTING,0);doorHazardTick(clk);assert(!doorHzRt.baselineClosed&&sends==0);
 observe(doorhazard::ID_DOOR_R,0x22);doorHazardTick(clk);assert(!doorHzRt.baselineClosed);
 closed();
 ++clk;observe(doorhazard::ID_DOOR_L,0x20);doorHazardTick(clk);assert(!doorHzRt.baselineClosed&&sends==0);
 closed();clk+=1001;doorHazardTick(clk);assert(!doorHzRt.baselineClosed);
 // Recovery, a missed RX and manual inputs invalidate any pending control.
 closed();doorHzRt.autoOwned=doorHzRt.wantToggle=true;park=true;doorHazardTick(clk);
 assert(!doorHzRt.autoOwned&&!doorHzRt.wantToggle&&doorHzRt.handoffRequired&&sends==0);park=false;
 observe(doorhazard::ID_LIGHTING,0x10);doorHazardTick(clk);
 assert(doorHzRt.handoffRequired&&sends==0);
 httpDoorHazardStats();assert(server.body.find("\"handoffRequired\":true")!=std::string::npos);
 observe(doorhazard::ID_LIGHTING,0);assert(!doorHzRt.handoffRequired);
 closed();locked=true;observe(doorhazard::ID_DOOR_L,0x21);locked=false;
 doorHazardTick(clk);assert(doorHzRt.baselineClosed&&doorHzRt.prevAnyOpen&&sends==0);
 closed();doorHzRt.autoOwned=doorHzRt.waitingFeedback=true;observe(doorhazard::ID_SWITCH_L,8);
 assert(!doorHzRt.autoOwned&&!doorHzRt.waitingFeedback&&!doorHzRt.baselineClosed);
 closed();observe(doorhazard::ID_DOOR_L,0x21,9);doorHazardTick(clk);assert(!doorHzRt.baselineClosed&&sends==0);
 // An uncertain control result must not retry; only simulate runtime state.
 closed();doorHzRt.waitingFeedback=true;doorHzRt.commandMs=clk-800;doorHzRt.expectOn=true;
 doorHazardTick(clk);assert(!doorHzRt.waitingFeedback&&!doorHzRt.autoOwned&&sends==0);
 // A non-identical reflected press within the upstream 400 ms guard must not
 // cancel ownership or the in-flight operation. A later manual press does.
 doorHzRt={};bodySwitchArbiter={};clk=3000;closed();
 observe(doorhazard::ID_SWITCH_L,0);observe(doorhazard::ID_DOOR_L,0x21);
 doorHazardTick(clk);assert(doorHzRt.pulsePressed&&doorHzRt.waitingFeedback);
 uint8_t reflected[8]={8,1};clk+=100;
 doorHazardObserve(P4_BODY,doorhazard::ID_SWITCH_L,reflected,8,clk,1);
 assert(doorHzRt.pulsePressed&&doorHzRt.waitingFeedback&&doorHzRt.userBlocks==0);
 clk=3400;doorHazardObserve(P4_BODY,doorhazard::ID_SWITCH_L,reflected,8,clk,1);
 assert(!doorHzRt.pulsePressed&&!doorHzRt.waitingFeedback&&doorHzRt.userBlocks==1);
 // A busy shared switch arbiter is a deferral, not a TX failure or handoff.
 doorHzRt={};bodySwitchArbiter={};clk=5000;closed();
 observe(doorhazard::ID_LIGHTING,0x10);observe(doorhazard::ID_SWITCH_L,0);
 doorHzRt.autoOwned=true;doorHzRt.autoOnMs=4000;doorHzRt.allClosedMs=4500;
 bodySwitchArbiter.epoch=1;bodySwitchArbiter.attempted=true;bodySwitchArbiter.lastAttemptMs=clk;
 unsigned before=sends;doorHazardTick(clk);
 assert(sends==before&&doorHzRt.autoOwned&&doorHzRt.closeLatch&&doorHzRt.wantToggle&&!doorHzRt.handoffRequired);
 clk+=10;doorHazardTick(clk);
 assert(sends==before+1&&doorHzRt.waitingFeedback&&doorHzRt.pulsePressed&&!doorHzRt.handoffRequired);

 auto owned=[](uint32_t now){
   doorHzRt={};bodySwitchArbiter={};clk=now;closed();
   observe(doorhazard::ID_LIGHTING,0x10);
   doorHzRt.autoOwned=true;doorHzRt.autoOnMs=clk-1000;doorHzRt.allClosedMs=clk-500;
 };
 for(uint32_t now:{10000u,0x80001000u,0xfffffff0u}){
   owned(now);before=sends;locked=true;
   observe(doorhazard::ID_DOOR_L,0x22);observe(doorhazard::ID_SWITCH_L,0);
   locked=false;doorHazardTick(clk);
   assert(sends==before+1&&doorHzRt.waitingFeedback&&doorHzRt.autoOwned);
 }
 for(unsigned sec:{301u,600u}){
   doorHzCfg.holdSec=sec;
   for(unsigned age:{300000u,sec*1000u-1,sec*1000u}){
     owned(10000);doorHzRt.autoOnMs=clk-age;
     observe(doorhazard::ID_DOOR_L,0x21);doorHzRt.prevAnyOpen=true;
     doorHazardTick(clk);assert(doorHzRt.closeLatch==(age==sec*1000u));
   }
 }
 doorHzCfg.holdSec=0;
 owned(20000);before=sends;locked=true;
 observe(doorhazard::ID_SWITCH_L,8);observe(doorhazard::ID_SWITCH_L,0);
 locked=false;doorHazardTick(clk);assert(!doorHzRt.autoOwned&&doorHzRt.userBlocks==1&&sends==before);
 owned(21000);locked=true;
 for(unsigned n=0;n<=DOOR_RX_CAPACITY;n++)observe(doorhazard::ID_DOOR_L,0x22);
 locked=false;doorHazardTick(clk);assert(doorHzRt.handoffRequired&&sends==before);
 owned(22000);locked=true;observe(doorhazard::ID_SWITCH_L,0);locked=false;
 ++canTxBarrierState.epoch;doorHazardTick(clk);--canTxBarrierState.epoch;
 assert(doorHzRt.handoffRequired&&sends==before);
 owned(23000);locked=true;observe(doorhazard::ID_SWITCH_L,0);locked=false;
 clk+=2000;doorHazardTick(clk);assert(doorHzRt.handoffRequired&&sends==before);
 owned(0xffff0000u);
 for(unsigned n=0;n<=1200;n++){
   observe(doorhazard::ID_DOOR_L,0x22);observe(doorhazard::ID_DOOR_R,0x22);
   observe(doorhazard::ID_LIGHTING,0x10);doorHazardTick(clk);clk+=100;
 }
 assert(doorHzRt.handoffRequired&&doorHzRt.handoffReason==4&&doorHzRt.lightOn&&!doorHzRt.autoOwned);
 httpDoorHazardStats();assert(server.body.find("\"handoffReason\":4")!=std::string::npos);
 observe(doorhazard::ID_SWITCH_L,0);doorHazardTick(clk);assert(sends==before);
 observe(doorhazard::ID_LIGHTING,0);assert(!doorHzRt.handoffRequired);
 owned(0xfffffff0u);observe(doorhazard::ID_SWITCH_L,8);
 clk+=doorhazard::USER_SUPPRESS_MS-1;doorHazardTick(clk);assert(doorHzRt.userSuppressed);
 ++clk;doorHazardTick(clk);assert(!doorHzRt.userSuppressed);
 server.args={{"enabled","0"}};httpDoorHazardUpdate();assert(server.status==200&&!doorHzCfg.enabled);
 doorHazardConfigLoad();assert(!doorHzCfg.enabled);nvs.clear();doorHazardConfigLoad();assert(!doorHzCfg.enabled);
 puts("PASS door hazard: config, invalid API, write/read failure, unsupported profile, stale observations, reset, manual priority and uncertain feedback");
}
'''
with tempfile.TemporaryDirectory() as td:
    td=Path(td)
    for header in ("Arduino.h", "Preferences.h"):
        (td/header).write_text("#pragma once\n")
    (td/"test.cpp").write_text(code)
    subprocess.run([os.environ.get("CXX","g++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I"+str(td), "-I"+str(root), str(td/"test.cpp"), "-o", str(td/"test")],check=True)
    subprocess.run([str(td/"test")],check=True)
