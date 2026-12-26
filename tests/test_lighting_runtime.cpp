#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <map>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0;
constexpr uint8_t P4_BODY=0,P4_CHASSIS=1,STALK_IDLE=0,TURN_SIGNAL_STALK=1;
#define pdMS_TO_TICKS(x) (x)
int canTxBarrierMutex=1,stateMux=0,nagCtxMux=0,blinkAMux=0;bool held=false,ready=true,passive=false,canTxAdministrativeHold=false,admission=true;
uint32_t now=100;struct{uint32_t epoch=3;}canTxBarrierState;
bool gateAPActive=true,dasAutopilotStateValid=true;uint8_t dasAutopilotState4=3,gear118Raw=4,activeTurn=0,activeTurnSignalVariant=1;
uint32_t lastDASStatusMillis=100,gear118Ms=100;
struct{bool vehicleSpeedValid=true;uint32_t lastVehicleSpeedMs=100;uint16_t vehicleSpeedRaw=1000;}nagCtx;
struct{uint8_t pendingDir=0;}blinkerTxRequestState;
void portENTER_CRITICAL(int*){}void portEXIT_CRITICAL(int*){}
int xSemaphoreTake(int,int){if(held)return 0;held=true;return 1;}void xSemaphoreGive(int){assert(held);held=false;}
uint32_t millis(){return now;}bool canUsbPassive(){return passive;}bool p4CanAllRunning(){return ready;}
uint8_t p4CanBusB(){return 1;}bool twaiNonSummonAdmissionOpen(){return admission;}
void vTaskDelay(int){}
struct CanFrame{uint32_t can_id=0;uint8_t can_dlc=0,bus=0,data[8]={};};
std::vector<CanFrame> sent;bool txSuccess=true;
int p4CanSendFrame(const CanFrame*f){assert(held);sent.push_back(*f);return txSuccess?0:-1;}
bool writeOk=true;
volatile bool eapNrPriorityHold=false;
std::map<std::string,uint32_t> nvs;
std::map<std::string,std::vector<uint8_t>> blobs;
struct Preferences{
 size_t putUChar(const char*k,uint8_t v){return putUInt(k,v)?1:0;}
 uint8_t getUChar(const char*k,uint8_t v){return uint8_t(getUInt(k,v));}
 bool begin(const char*,bool){return true;}
 bool isKey(const char*k){return blobs.count(k)||nvs.count(k);}
 size_t getBytesLength(const char*k){return blobs.count(k)?blobs[k].size():0;}
 size_t getBytes(const char*k,void*out,size_t n){if(getBytesLength(k)!=n)return 0;memcpy(out,blobs[k].data(),n);return n;}
 size_t putBytes(const char*k,const void*in,size_t n){if(!writeOk)return 0;auto p=(const uint8_t*)in;blobs[k]={p,p+n};return n;}
 uint32_t getUInt(const char*k,uint32_t v){auto it=nvs.find(k);return it==nvs.end()?v:it->second;}
 size_t putUInt(const char*k,uint32_t v){if(!writeOk)return 0;nvs[k]=v;return 4;}void end(){}
};
#include "runtime_gate_pure.h"
#include "lighting/lighting_runtime.h"
struct String:std::string{
 using std::string::string;String(std::string s):std::string(s){}
 String(unsigned n):std::string(std::to_string(n)){}
 String(unsigned long n):std::string(std::to_string(n)){}
 int toInt()const{try{return std::stoi(*this);}catch(...){return 0;}}
 String substring(size_t a)const{return String(substr(a));}
};
struct{std::map<std::string,String> args;int status=0;String body;bool hasArg(const char*k){return args.count(k);}String arg(const char*k){return args[k];}void send(int code,const char*,const String&b){status=code;body=b;}}server;
#include "lighting/lighting_bridge.h"
void fresh(){lastDASStatusMillis=gear118Ms=nagCtx.lastVehicleSpeedMs=now;}
void stalk(uint8_t push,uint8_t turn=0,uint8_t bus=0){uint8_t d[4]={0,0xc7,0xb0,0x31};d[1]|=push<<4;d[2]|=turn;d[0]=leftStalkChecksumPure(d,7);lightingObserve(bus,0x249,4,d,3,now);}
void dark(){uint8_t d[8]={};lightingObserve(0,0x3f5,8,d,3,now);}
void body(){uint8_t d[8]={0xf1,0x09,0x20,0xa1,0x42,0xa9,0x35,0};d[7]=teslaAdditiveChecksumPure(0x3e9,d);lightingObserve(0,0x3e9,8,d,3,now);}
void pedal(bool pressed,bool hard){uint8_t d[8]={};d[2]=pressed?2:0;d[3]=hard?81:0;lightingObserve(1,0x39d,5,d,3,now);}
void reset(){lightingState={};nvs.clear();blobs.clear();sent.clear();now=100;fresh();gateAPActive=true;lightingPermission=false;lightingBrakeMode=0;lightingHighStrobePermission=lightingRearFogPermission=false;canTxAdministrativeHold=false;activeTurnSignalVariant=1;txSuccess=ready=true;passive=false;activeTurn=0;canTxBarrierState.epoch=3;}
void rawStalk(uint8_t dir,uint8_t counter){uint8_t d[4]={0,uint8_t(0xc0u|(dir<<4)|counter),0xb0,0x31};d[0]=leftStalkChecksumPure(d,counter);lightingObserve(0,0x249,4,d,3,now);}
void scroll(bool held,uint8_t mux=1,uint8_t bus=0){uint8_t d[8]={mux,uint8_t(held?0x20:0),uint8_t(held?0x3f:0),0,0,0,0,0x80};lightingObserve(bus,0x3c2,8,d,3,now);}
void fogTemplate(){uint8_t d[8]={0x54,0x23,0x11,0x87,0x42,0x98,0xba,0xdc};lightingObserve(0,0x273,8,d,3,now);}
void armHigh(){rawStalk(0,0);for(uint8_t i=0;i<3;i++){now+=100;rawStalk(1,2*i+1);if(i<2){now+=100;rawStalk(0,2*i+2);}}}
int main(){
 // Permission alone never forces a beam. Body bus only; push toggles inside AP.
 reset();assert(lightingSettingsSave(true,0));body();stalk(0);lightingService();assert(sent.empty());
 stalk(2,0,1);lightingService();assert(!lightingState.run.running&&sent.empty());
 stalk(2);assert(lightingState.run.running);lightingService();assert(sent.size()==1&&sent.back().can_id==0x3e9);
 assert(sent.back().bus==0&&sent.back().data[0]==0xf1&&(sent.back().data[1]&0x18)==0x10&&sent.back().data[3]==0xa1);
 assert(sent.back().data[7]==teslaAdditiveChecksumPure(0x3e9,sent.back().data));
 // Car returns idle: a continuous-counter four-PUSH train, 10ms apart.
 now=230;fresh();stalk(0);body();dark();size_t first=sent.size();lightingService();
 int pushes=0;uint8_t prev=7;
 for(int i=0;i<4;i++){
  if(i){now+=10;fresh();first=sent.size();lightingService();}
  // BODY decision and stalk top-up have independent output order.
  size_t matches=0,index=0;for(size_t k=first;k<sent.size();++k)if(sent[k].can_id==0x249){index=k;++matches;}
  assert(matches==1);
  const auto &f=sent[index];assert(f.bus==0&&f.can_dlc==4);
  assert(((f.data[1]>>4)&3)==2&&(f.data[1]&15)==((prev+1)&15));prev=f.data[1]&15;
  assert(f.data[2]==0xb0&&f.data[3]==0x31&&f.data[0]==leftStalkChecksumPure(f.data,prev));pushes++;
  auto copy=f;lightingObserve(0,0x249,4,copy.data,3,now+1);assert(lightingState.run.running);
 }
 assert(pushes==4);
 // Second driver PUSH after echo guard stops ALL high-beam writes.
 now=1100;fresh();stalk(0);stalk(2);assert(!lightingState.run.running);auto n=sent.size();lightingService();assert(sent.size()==n);
 now+=600;fresh();stalk(0);stalk(2);assert(lightingState.run.running);gateAPActive=false;lightingService();assert(!lightingState.run.running);
 // Stale AP and missing timestamps close the gate.
 gateAPActive=true;lastDASStatusMillis=0;assert(!lightingApSnapshot(now));lastDASStatusMillis=100;now=4000;assert(!lightingApSnapshot(now));
 // Dynamic brake: only D, pedal, >8km/h; modifies no hazard/headlight bits.
 reset();assert(lightingSettingsSave(false,1));body();pedal(true,false);lightingService();assert(sent.size()==1);
 assert(sent.back().data[0]==0xf1&&sent.back().data[1]==0x09&&sent.back().data[3]==0xa1&&(sent.back().data[2]&0x40));
 now+=20;pedal(false,false);lightingService();assert((sent.back().data[2]&0x40)==0);
 n=sent.size();now+=20;nagCtx.vehicleSpeedRaw=600;pedal(true,false);lightingService();assert(sent.size()==n);
 now+=20;pedal(false,false);lightingService();nagCtx.vehicleSpeedRaw=601;pedal(true,false);lightingService();assert(sent.size()==n+1);
 // Invalid/stale brake data cannot hold the dynamic request indefinitely.
 now+=301;fresh();lightingService();assert(!lightingState.dynamic.requested&&(sent.back().data[2]&0x40)==0);
 reset();lightingSettingsSave(false,2);body();pedal(true,false);lightingService();assert(sent.empty());pedal(true,true);lightingService();assert(!sent.empty());
 // No output when passive, held, not ready, or after recovery epoch change.
 n=sent.size();passive=true;now+=20;lightingService();assert(sent.size()==n);passive=false;ready=false;lightingService();assert(sent.size()==n);ready=true;
 canTxBarrierState.epoch++;lightingService();assert(sent.size()==n&&!lightingState.body.valid);
 // Failed enqueue does not consume stalk train or counter; normal blinker wins.
 reset();lightingSettingsSave(true,0);body();stalk(2);now=230;fresh();stalk(0);dark();txSuccess=false;lightingService();assert(lightingState.train.left==4&&lightingState.stalk.counter==7);
 txSuccess=true;activeTurn=6;now+=10;lightingService();assert(sent.back().can_id==0x3e9);activeTurn=0;now+=10;lightingService();assert(sent.back().can_id==0x249);
 // Reject malformed frames and never arm the saved permission on stalkless profiles.
 reset();uint8_t bad[8]={};lightingObserve(0,0x249,3,bad,3,now);lightingObserve(0,0x249,4,bad,3,now);lightingObserve(0,0x3e9,8,bad,3,now);assert(!lightingState.stalk.valid&&!lightingState.body.valid);
 lightingSettingsSave(true,0);activeTurnSignalVariant=2;stalk(2);body();lightingService();assert(!lightingState.run.running&&sent.empty());activeTurnSignalVariant=1;
 // Persistent settings, failed saves and strict API validation.
 assert(lightingSettingsSave(true,2));lightingPermission=false;lightingBrakeMode=0;lightingSettingsLoad();assert(lightingPermission&&lightingBrakeMode==2);
 writeOk=false;assert(!lightingSettingsSave(false,0)&&!lightingPermission&&lightingBrakeMode==0);writeOk=true;
 server.args={{"dynamicBrakeMode","junk"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"apForcedHighBeam","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingPermission);
 activeTurnSignalVariant=2;server.args={{"apForcedHighBeam","1"}};httpFfLightingUpdate();assert(server.status==409&&!lightingPermission);
 httpFfLightingStats();assert(server.status==200);
 // Triple pull only, no output from permission or two pulls; 70ms halves.
 reset();lightingSettingsSave(false,0,true,false);rawStalk(0,0);lightingService();assert(sent.empty());
 armHigh();assert(lightingState.strobe.high.armed);lightingService();assert(sent.size()==1&&sent.back().can_id==0x249);
 assert((sent.back().data[1]&0x30)==0x10&&sent.back().data[2]==0xb0&&sent.back().data[3]==0x31);
 auto own=sent.back();lightingObserve(0,0x249,4,own.data,3,now+1);assert(lightingState.strobe.high.armed);
 now+=69;lightingService();assert((sent.back().data[1]&0x30)==0x10);
 now++;lightingService();assert((sent.back().data[1]&0x30)==0);
 now+=70;lightingService();assert((sent.back().data[1]&0x30)==0x10);
 // Source stays fresh; a fourth genuine pull beyond the cancel guard stops it.
 now+=600;rawStalk(0,12);now+=50;rawStalk(1,13);assert(!lightingState.strobe.high.armed);lightingService();assert((sent.back().data[1]&0x30)==0);
 // Switch OFF releases the injected PULL; ordinary blinkers keep priority.
 reset();lightingSettingsSave(false,0,true,false);armHigh();activeTurn=6;lightingService();assert(sent.empty());activeTurn=0;lightingService();assert(sent.size()==1);
 assert(lightingSettingsSave(false,0,false,false));n=sent.size();now+=20;lightingService();assert(sent.size()==n&&!lightingState.strobe.release);
 // Failed enqueue consumes neither level nor counter; a later service tick retries.
 reset();lightingSettingsSave(false,0,true,false);armHigh();txSuccess=false;lightingService();n=sent.size();const uint8_t c=lightingState.stalk.counter;
 now+=5;lightingService();assert(sent.size()==n+1&&lightingState.stalk.counter==c);now+=15;txSuccess=true;lightingService();assert(sent.size()==n+2);
 assert(sent.back().data[0]==leftStalkChecksumPure(sent.back().data,sent.back().data[1]&15));
 // Rear fog: no auto-run on permission/held startup, MUX1 gesture only, 20 flashes.
 reset();lightingSettingsSave(false,0,false,true);assert(lightingFogTriggerSave(0));fogTemplate();scroll(true);lightingService();assert(sent.empty());scroll(false);scroll(true,0);scroll(true,1,1);assert(lightingState.strobe.fogEdges==0);
 scroll(true);assert(lightingState.strobe.fogEdges==40);lightingService();assert(sent.size()==1);
 assert(sent.back().can_id==0x273&&sent.back().bus==0&&(sent.back().data[2]&0x80));
 for(int edge=1;edge<40;edge++){now+=100;fogTemplate();scroll(true);lightingService();assert(sent.size()==size_t(edge+1));}
 assert(lightingState.strobe.fogEdges==0&&!lightingState.strobe.fogOn);
 for(auto &f:sent){assert(f.can_id==0x273&&f.data[0]==0x54&&f.data[1]==0x23&&(f.data[2]&0x7f)==0x11&&f.data[7]==0xdc);}
 n=sent.size();now+=100;scroll(true);lightingService();assert(sent.size()==n);scroll(false);scroll(true);assert(lightingState.strobe.fogEdges==40);
 // OFF sends one final dark level. Bad templates and transport holds never send.
 lightingService();assert(lightingState.strobe.fogOn);lightingSettingsSave(false,0);now+=100;lightingService();assert(!lightingState.strobe.fogOn&&!lightingState.strobe.fogRelease);
 reset();lightingSettingsSave(false,0,true,true);armHigh();passive=true;lightingService();assert(sent.empty()&&!lightingState.strobe.high.armed);passive=false;
 lightingSettingsSave(false,0,true,true);armHigh();canTxBarrierState.epoch++;lightingService();assert(sent.empty());
 // Persist both permissions without restoring any run or gesture state.
 reset();assert(lightingSettingsSave(true,2,true,true));lightingPermission=lightingHighStrobePermission=lightingRearFogPermission=false;lightingBrakeMode=0;lightingSettingsLoad();
 assert(lightingPermission&&lightingBrakeMode==2&&lightingHighStrobePermission&&lightingRearFogPermission&&!lightingState.strobe.high.armed);
 server.args={{"rearFogStrobe","bad"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"rearFogStrobe","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingRearFogPermission&&lightingHighStrobePermission);
 activeTurnSignalVariant=2;server.args={{"highBeamStrobe","1"}};httpFfLightingUpdate();assert(server.status==200);
 server.args={{"highBeamStrobe","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingHighStrobePermission);

 // Production API: whole-request validation before persistence.
 reset();server.args={{"highSec","6"},{"fg","junk"},{"ambientLo","bad"}};
 httpFfLightingUpdate();assert(server.status==400&&blobs.empty());
 server.args={{"highSec","8"},{"fogSec","9"},{"highTrig","1"}};
 httpFfLightingUpdate();assert(server.status==200&&lightingHighSec==8&&lightingFogSec==9&&lightingHighTrigger==1);
 lightingSettingsLoad();assert(lightingConfigOk&&lightingHighSec==8&&lightingFogSec==9);
 reset();lightingSettingsSave(false,0,true,false);armHigh();lightingService();
 n=sent.size();now+=201;lightingService();assert(sent.size()==n&&!lightingState.strobe.high.armed);
 reset();nvs["highTrig"]=2;lightingSettingsLoad();assert(lightingHighTrigger==0&&!lightingHighStrobePermission);
 reset();lightingPermission=true;lightingSettingsLoad();assert(!lightingPermission);

 // Retain original legacy-bit regression, now using actual runtime decode.
 for(int lite=0;lite<2;++lite)for(unsigned v=0;v<32;++v){
   reset();nvs[lite?"lightingLite":"lighting"]=0x100u|v;
   lightingSettingsLoad();const auto mode=(v>>1)&3;
   assert(lightingPermission==(mode<=2&&(v&1)));
   assert(lightingHighStrobePermission==(lite&&mode<=2&&(v&8)));
   assert(lightingRearFogPermission==(lite&&mode<=2&&(v&16)));
   assert(lightingBrakeMode==(mode<=2?mode:0));
 }

}
