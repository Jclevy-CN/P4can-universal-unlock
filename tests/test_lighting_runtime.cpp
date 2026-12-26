#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <map>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0;
constexpr uint8_t P4_BODY=0,P4_CHASSIS=1,P4_PARTY=2,STALK_IDLE=0;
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
#include "vehicle_profile.h"
bool vehicleProfileSetupMode=false,vehicleProfileNvsError=false,bodyProfileSupported=true;
bool activeProfileBodyControlsSupported(){return bodyProfileSupported;}
uint8_t testVehicleProfile=VEHICLE_MODEL_Y_LEGACY;
HighBeamInput activeProfileHighBeamInput(){
 return !vehicleProfileSetupMode&&!vehicleProfileNvsError&&bodyProfileSupported?
   vehicleProfileHighBeamInput(testVehicleProfile,vehicleProfileDefaultTopology(testVehicleProfile)):HIGH_BEAM_INPUT_NONE;
}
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
void blindFrame(uint8_t left,uint8_t right,uint8_t counter,uint8_t bus=P4_PARTY,bool checksum=true){
 uint8_t d[8]={uint8_t((left<<4)|(right<<6)),0,0,0,0,0,uint8_t(counter<<4),0};
 d[7]=teslaAdditiveChecksumPure(0x39b,d);if(!checksum)d[7]^=1;
 lightingObserve(bus,0x39b,8,d,canTxBarrierState.epoch,now);
}
void speedFrame(int32_t speedX100,uint8_t counter,uint8_t bus=P4_PARTY,bool checksum=true){
 const uint16_t raw=uint16_t((speedX100+4000)/8);
 uint8_t d[8]={0,uint8_t((raw<<4)|(counter&15u)),uint8_t(raw>>4),0,0,0,0,0};
 d[0]=lightingSpeedChecksumPure(d);if(!checksum)d[0]^=1;
 lightingObserve(bus,0x257,8,d,canTxBarrierState.epoch,now);
}
void fogOemOn(){uint8_t d[8]={1,2,0x80,4,5,6,7,8};lightingObserve(P4_BODY,0x273,8,d,canTxBarrierState.epoch,now);}
void ambientCar(){uint8_t d[7]={0x08,17,34,51,120,0xf9,1};lightingObserve(P4_BODY,0x679,7,d,canTxBarrierState.epoch,now);}
void ambientScopedCar(uint8_t zones=0x3f,uint8_t level=80,uint8_t mode=0x0a){
 uint8_t d[7]={mode,17,34,51,level,0x06,0xa0};lightingAmbientSetZonesPure(d,zones);
 lightingObserve(P4_BODY,0x679,7,d,canTxBarrierState.epoch,now);
}
void apSample(uint8_t state){dasAutopilotState4=state;dasAutopilotStateValid=true;gateAPActive=dasStateApActivePure(true,state);lastDASStatusMillis=now;}
void fresh(){lastDASStatusMillis=gear118Ms=nagCtx.lastVehicleSpeedMs=now;}
void stalk(uint8_t push,uint8_t turn=0,uint8_t bus=0){uint8_t d[4]={0,0xc7,0xb0,0x31};d[1]|=push<<4;d[2]|=turn;d[0]=leftStalkChecksumPure(d,7);lightingObserve(bus,0x249,4,d,3,now);}
void dark(){uint8_t d[8]={};lightingObserve(0,0x3f5,8,d,3,now);}
void body(){uint8_t d[8]={0xf1,0x09,0x20,0xa1,0x42,0xa9,0x35,0};d[7]=teslaAdditiveChecksumPure(0x3e9,d);lightingObserve(0,0x3e9,8,d,3,now);}
void pedal(bool pressed,bool hard){uint8_t d[8]={};d[2]=pressed?2:0;d[3]=hard?81:0;lightingObserve(1,0x39d,5,d,3,now);}
void reset(){testVehicleProfile=VEHICLE_MODEL_Y_LEGACY;vehicleProfileSetupMode=vehicleProfileNvsError=false;bodyProfileSupported=true;lightingState={};nvs.clear();blobs.clear();sent.clear();now=100;fresh();gateAPActive=true;lightingPermission=false;lightingBrakeMode=0;lightingHighStrobePermission=lightingRearFogPermission=false;canTxAdministrativeHold=false;activeTurnSignalVariant=1;txSuccess=ready=true;passive=false;activeTurn=0;canTxBarrierState.epoch=3;}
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
 lightingSettingsSave(true,0);testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;activeTurnSignalVariant=2;stalk(2);body();lightingService();assert(!lightingState.run.running&&sent.empty());activeTurnSignalVariant=1;
 // Persistent settings, failed saves and strict API validation.
 assert(lightingSettingsSave(true,2));lightingPermission=false;lightingBrakeMode=0;lightingSettingsLoad();assert(lightingPermission&&lightingBrakeMode==2);
 writeOk=false;assert(!lightingSettingsSave(false,0)&&!lightingPermission&&lightingBrakeMode==0);writeOk=true;
 server.args={{"dynamicBrakeMode","junk"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"apForcedHighBeam","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingPermission);
 testVehicleProfile=VEHICLE_MODEL_YL;server.args={{"apForcedHighBeam","1"}};httpFfLightingUpdate();assert(server.status==409&&!lightingPermission);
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
 reset();lightingSettingsSave(false,0,false,true);assert(lightingSecsSave(6,4));assert(lightingFogTriggerSave(0));fogTemplate();scroll(true);lightingService();assert(sent.empty());scroll(false);scroll(true,0);scroll(true,1,1);assert(lightingState.strobe.fogEdges==0);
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
 // Independent input routing: Juniper has a turn stalk but a high-beam button.
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_Y_JUNIPER,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_BUTTON);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_3_HIGHLAND,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_BUTTON);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_Y_LEGACY,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_STALK);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_YL,VEHICLE_TOPOLOGY_TRIPLE_YL)==HIGH_BEAM_INPUT_NONE);
 reset();testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;activeTurnSignalVariant=1;
 server.args={{"apForcedHighBeam","1"}};httpFfLightingUpdate();assert(server.status==200);
 body();stalk(0);stalk(2);lightingService();assert(!lightingState.run.running&&sent.empty());
 auto button=[&](bool down){uint8_t d[8]={1,0,0,0,0,uint8_t(down?0x80:0),0,0};lightingObserve(P4_BODY,0x3c2,8,d,3,now);};
 auto latched=[&](){uint8_t d[8]={0,0,0,0x20,0x20,0,0,0};lightingObserve(P4_BODY,0x3f5,8,d,3,now);};
#if defined(P4_LIGHTING_CLOSED_COURSE) && P4_LIGHTING_CLOSED_COURSE == 1
 // Course build: real press toggles an observation with OEM-gated BODY requests, never replays a
 // physical button frame. Valid feedback and fresh AP/template are required.
 auto report=[&](uint8_t lamp){uint8_t d[8]={lamp};lightingObserve(P4_BODY,0x3f6,8,d,3,now);};
 auto samples=[&](){fresh();body();latched();report(0x50);};
 samples();button(true);lightingService();assert(!lightingState.apButtonCourse.running&&sent.empty());
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);lightingService();
 assert(lightingState.apButtonCourse.running&&sent.size()==1&&sent.back().can_id==0x3e9);
 assert((sent.back().data[1]&0x18)==0x10);
 assert(ffLightingConfigJson().find("\"apCourseTestActive\":true")!=std::string::npos);
 now+=100;samples();button(true);lightingService();assert(lightingState.apButtonCourse.running);
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);n=sent.size();lightingService();
 assert(!lightingState.apButtonCourse.running&&sent.size()==n);
 // A new edge is required after cancellation, failure or staleness.
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);lightingService();assert(lightingState.apButtonCourse.running);
 now+=100;samples();report(0x80);n=sent.size();lightingService();
 assert(!lightingState.apButtonCourse.running&&sent.size()==n);
 now+=100;samples();button(true);lightingService();assert(!lightingState.apButtonCourse.running);
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);lightingService();assert(lightingState.apButtonCourse.running);
 const uint32_t courseStart=now;
 while(now-courseStart<3600000u){now+=100;samples();button(false);lightingService();}
 assert(lightingState.apButtonCourse.running&&lightingState.apButtonCourse.elapsedMs==3600000u);
 assert(ffLightingConfigJson().find("\"apCourseRunSec\":3600")!=std::string::npos);
 // A native dip keeps observation running but stops all new BODY writes.
 n=sent.size();now+=100;samples();report(0);button(false);lightingService();
 assert(lightingState.apButtonCourse.running&&lightingState.apButtonCourse.relinquished&&sent.size()==n);
 now+=100;samples();button(false);lightingService();assert(sent.size()==n);
 now+=100;samples();button(true);lightingService();assert(!lightingState.apButtonCourse.running);
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);txSuccess=false;lightingService();
 assert(!lightingState.apButtonCourse.running);txSuccess=true;
 now+=100;samples();button(false);lightingService();
 now+=100;samples();button(true);lightingService();assert(lightingState.apButtonCourse.running);
 now+=201;fresh();latched();report(0);button(false);n=sent.size();lightingService();
 assert(!lightingState.apButtonCourse.running&&sent.size()==n);
 // A dark native state still permits watching the explicit user session,
 // but not writing a request against the OEM decision.
 now+=100;samples();report(0);button(false);lightingService();
 now+=100;samples();report(0);button(true);n=sent.size();lightingService();
 assert(lightingState.apButtonCourse.running&&sent.size()==n);
 assert(ffLightingConfigJson().find("\"apCourseOutputAllowed\":false")!=std::string::npos);
 for(const auto &f:sent)assert(f.can_id==0x3e9);
 reset();testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;assert(lightingSettingsSave(true,0,true,false));assert(lightingHighTriggerSave(1));
 samples();button(false);now+=100;samples();button(true);lightingService();
 assert(lightingState.apButtonCourse.running&&!lightingState.strobe.high.armed);
 gateAPActive=false;now+=100;button(true);n=sent.size();lightingService();
 assert(!lightingState.apButtonCourse.running&&!lightingState.strobe.high.armed&&sent.size()==n);
 now+=100;button(false);lightingService();now+=100;button(true);lightingService();assert(lightingState.strobe.high.armed);
#else
 // Startup held, short tap, and an OEM latch without a new valid gesture do not arm.
 button(true);latched();lightingService();assert(!lightingState.apButton.running);
 now+=100;fresh();button(false);dark();lightingService();
 now+=100;fresh();button(true);dark();lightingService();
 now+=100;fresh();button(false);latched();lightingService();assert(!lightingState.apButton.running);
 // Native long press, fresh feedback, no synthetic button or body requests.
 now+=100;fresh();dark();button(false);lightingService();
 now+=100;fresh();button(true);dark();lightingService();
 for(int i=0;i<25;i++){now+=100;fresh();button(true);dark();lightingService();}
 latched();lightingService();assert(lightingState.apButton.running&&sent.empty());
 now+=100;fresh();button(false);latched();lightingService();assert(lightingState.apButton.running);
 // Explicit next press cancels immediately, even if OEM has not published OFF.
 now+=100;fresh();button(true);latched();lightingService();assert(!lightingState.apButton.running&&sent.empty());
 now+=100;fresh();button(false);dark();lightingService();
 // A separate deliberate hold can confirm again. Native dip cancels and
 // does not re-arm merely because feedback returns.
 now+=100;fresh();button(true);dark();lightingService();
 for(int i=0;i<25;i++){now+=100;fresh();button(true);dark();lightingService();}
 latched();lightingService();assert(lightingState.apButton.running);
 now+=100;fresh();button(false);dark();lightingService();assert(!lightingState.apButton.running);
 now+=100;fresh();button(false);latched();lightingService();assert(!lightingState.apButton.running&&sent.empty());
 // Direct AP exit, stale button/feedback, and explicit disable reset without TX.
 lightingState.apButton.running=true;gateAPActive=false;lightingService();assert(!lightingState.apButton.running);
 gateAPActive=true;lightingState.apButton.running=true;now+=701;fresh();lightingService();assert(!lightingState.apButton.running);
 // AP reserves the button for OEM even when strobe hold is configured.
 reset();testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;assert(lightingSettingsSave(true,0,true,false));assert(lightingHighTriggerSave(1));
 button(false);now+=100;fresh();button(true);lightingService();
 assert(!lightingState.strobe.high.armed&&!lightingState.apButton.running&&sent.empty());
 auto status=ffLightingConfigJson();assert(status.find("\"apHighBeamSupported\":true")!=std::string::npos&&status.find("\"apHighBeamInput\":\"button\"")!=std::string::npos);
 gateAPActive=false;now+=100;fresh();button(true);lightingService();assert(!lightingState.strobe.high.armed&&sent.empty());
 // Only a new press after release outside AP may go to the old strobe path.
 now+=100;button(false);lightingService();now+=100;button(true);lightingService();assert(lightingState.strobe.high.armed);
#endif
 testVehicleProfile=VEHICLE_MODEL_YL;
 server.args={{"apForcedHighBeam","1"}};httpFfLightingUpdate();assert(server.status==409);
 server.args={{"apForcedHighBeam","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingPermission);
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

 // Canonical v1 migration keeps existing settings; all new permissions OFF.
 reset();
 LightingConfig legacy;legacy.version=1;legacy.fogSec=6;legacy.ambient=1;legacy.preset=4;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&legacy),18));
 lightingSettingsLoad();auto migrated=lightingConfigSnapshot();
 assert(lightingConfigOk&&migrated.version==7&&migrated.ambient&&migrated.preset==4);
 assert(!migrated.apEnter&&!migrated.apExit&&!migrated.blind&&migrated.blindNight==60);
 server.args={{"apEnter","1"},{"apExit","1"},{"apEnterSec","2"},{"apExitSec","2"}};
 httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();
 assert(lightingAmbientConfig.apEnter&&lightingAmbientConfig.apExit);
 server.args={{"blind","1"},{"apEnter","0"}};httpFfLightingUpdate();
 assert(server.status==200&&!lightingAmbientConfig.apEnter&&lightingAmbientConfig.blind);
 server.args={{"apExitColor","4junk"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"apExitSec","6"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"apEnterLevel","101"}};httpFfLightingUpdate();assert(server.status==400);
 // No event from initial AP active state, unknown samples or an absent template.
 reset();LightingConfig ambientCfg;ambientCfg.apEnter=ambientCfg.apExit=1;assert(lightingConfigSave(ambientCfg));
 apSample(3);ambientCar();now+=50;lightingService();assert(sent.empty());
 now+=10;apSample(7);lightingService();now+=10;apSample(1);lightingService();assert(sent.empty());
 // New effects only follow a genuine OEM frame; no free-running or
 // retransmission on the same frame. 0x679 is never emitted on another bus.
 now=220;apSample(3);lightingService();assert(sent.empty());
 now=600;ambientCar();now+=5;lightingService();
 assert(sent.size()==1&&sent.back().can_id==0x679&&sent.back().bus==P4_BODY&&
        sent.back().data[1]==LIGHTING_AMBIENT_PRESETS[1].r&&
        sent.back().data[3]==LIGHTING_AMBIENT_PRESETS[1].b&&lightingState.ambApplied);
 now+=5;apSample(5);lightingService();assert(sent.size()==1&&lightingState.ambApPulse.started==220);
 now=2210;apSample(5);lightingService();assert(sent.size()==1);
 now=2600;ambientCar();now+=5;apSample(5);lightingService();
 assert(!lightingState.ambApplied&&sent.back().data[1]==17&&sent.back().data[4]==120);
 n=sent.size();now+=50;apSample(5);lightingService();assert(sent.size()==n);
 now+=50;apSample(1);lightingService();assert(sent.size()==n);
 now=3100;ambientCar();now+=5;apSample(1);lightingService();
 // A previous restoration echo may suppress an identical OEM frame for the
 // echo window; following is deferred until a genuinely observed frame.
 now=3600;ambientCar();now+=5;apSample(1);lightingService();
 assert(lightingState.ambAppliedOwner==LightingAmbientOwner::ApExit);
 assert(sent.back().data[1]==LIGHTING_AMBIENT_PRESETS[5].r&&sent.back().data[2]==LIGHTING_AMBIENT_PRESETS[5].g);
 // Failed restoration retains ownership; retry only on another genuine frame.
 now=5100;ambientCar();now+=5;apSample(1);txSuccess=false;lightingService();assert(lightingState.ambApplied);
 const auto failedCount=sent.size();now+=10;txSuccess=true;lightingService();assert(sent.size()==failedCount);
 now=5600;ambientCar();now+=5;apSample(1);lightingService();assert(!lightingState.ambApplied&&sent.back().data[1]==17);
 // Losing the real AP signal cannot be mistaken for an AP exit.
 reset();assert(lightingConfigSave(ambientCfg));apSample(1);ambientCar();now+=50;lightingService();
 now+=50;apSample(3);lightingService();now=600;ambientCar();now+=5;lightingService();assert(lightingState.ambApplied);
 now+=50;dasAutopilotStateValid=false;lightingService();assert(lightingState.ambApPulse.event==LightingAmbientOwner::None);
 now=1100;ambientCar();now+=5;lightingService();assert(!lightingState.ambApplied&&sent.back().data[1]==17);
 n=sent.size();now+=50;apSample(1);lightingService();assert(sent.size()==n);
 // High-rate OEM ambient stream blocks all output including release; no late pulse.
 reset();assert(lightingConfigSave(ambientCfg));apSample(1);ambientCar();lightingService();
 now+=50;apSample(3);lightingService();now=600;ambientCar();now+=5;lightingService();assert(lightingState.ambApplied);
 now+=10;ambientCar();now+=20;ambientCar();n=sent.size();
 now+=5;lightingService();assert(sent.size()==n&&!lightingState.ambApplied);
 now+=500;apSample(3);lightingService();assert(sent.size()==n);
 // Recovery invalidates both owner and baseline.
 canTxBarrierState.epoch++;lightingService();assert(!lightingState.ambApplied);
 now+=50;ambientCar();lightingService();assert(sent.size()==n);
 // Priority contract including a future verified blind warning.
 assert(lightingAmbientChoose(false,true,true,LightingAmbientOwner::ApEnter)==LightingAmbientOwner::Blind);
 assert(lightingAmbientChoose(false,false,true,LightingAmbientOwner::ApExit)==LightingAmbientOwner::Turn);
 assert(lightingAmbientChoose(true,true,true,LightingAmbientOwner::ApEnter)==LightingAmbientOwner::None);
 // Blind warning pure logic: no source, stale warning or clear warning cannot trigger.
 LightingAmbientBlindSample blind{};
 assert(!lightingAmbientBlindActive(blind,100,500));
 blind={true,true,true,true,100};assert(lightingAmbientBlindActive(blind,600,500));
 assert(!lightingAmbientBlindActive(blind,601,500)&&lightingAmbientBlindLevel(blind,100,60)==100);
 blind.daytime=false;assert(lightingAmbientBlindLevel(blind,100,60)==60);
 blind.dayKnown=false;assert(lightingAmbientBlindLevel(blind,40,60)==40);
 blind.warning=false;assert(!lightingAmbientBlindActive(blind,150,500));
 // Missing/expired template and a stale AP sample are not events.
 reset();assert(lightingConfigSave(ambientCfg));apSample(1);lightingService();
 now+=50;apSample(3);lightingService();assert(sent.empty());
 now+=50;ambientCar();now+=50;apSample(3);lightingService();assert(sent.empty());
 now+=3100;lightingService();assert(sent.empty());
 now+=50;apSample(1);lightingService();assert(sent.empty());

 // V2 migration retains independent AP settings, all new fog permissions OFF.
 reset();LightingConfig v2;v2.version=2;v2.fogSec=6;v2.apEnter=1;v2.apExitColor=4;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v2),30));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==7&&lightingAmbientConfig.apEnter&&lightingAmbientConfig.apExitColor==4);
 assert(!lightingAmbientConfig.fogAuto&&lightingAmbientConfig.fogMinKph==40&&lightingAmbientConfig.fogAutoCount==30);
 server.args={{"fogAuto","1"},{"fogDecelX10","50"},{"fogAutoCount","30"},{"fogCooldown","10"}};
 httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.fogAuto);
 server.args={{"fogAutoCount","31"},{"apEnter","0"}};httpFfLightingUpdate();assert(server.status==400&&lightingAmbientConfig.apEnter);
 server.args={{"fogMinKph","39"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"fogWindow","5x"}};httpFfLightingUpdate();assert(server.status==400);
 // V3 monitor permission is not carried into new live-output permission.
 reset();LightingConfig v3;v3.version=3;v3.fogSec=6;v3.fogAutoCount=6;v3.blind=1;v3.blindColor=4;v3.blindNight=40;v3.apEnter=1;v3.fogAuto=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v3),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==7&&!lightingAmbientConfig.blind&&
   lightingAmbientConfig.blindColor==4&&lightingAmbientConfig.blindNight==40&&lightingAmbientConfig.apEnter&&!lightingAmbientConfig.fogAuto);
 bodyProfileSupported=false;server.args={{"blind","1"}};httpFfLightingUpdate();assert(server.status==409&&!lightingAmbientConfig.blind);
 bodyProfileSupported=true;httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.blind);
 vehicleProfileSetupMode=true;assert(!lightingBlindAmbientSupported());vehicleProfileSetupMode=false;
 vehicleProfileNvsError=true;assert(!lightingBlindAmbientSupported());vehicleProfileNvsError=false;
 bodyProfileSupported=false;server.args={{"blind","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingAmbientConfig.blind);
 // v4 retains existing blind permission while clearing legacy fog-monitor permission.
 reset();LightingConfig v4;v4.version=4;v4.fogSec=6;v4.fogAutoCount=6;v4.blind=1;v4.fogAuto=1;v4.fogMinKph=55;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v4),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==7&&lightingAmbientConfig.blind&&
   !lightingAmbientConfig.fogAuto&&lightingAmbientConfig.fogMinKph==55);
 bodyProfileSupported=false;server.args={{"fogAuto","1"}};httpFfLightingUpdate();assert(server.status==409);
 bodyProfileSupported=true;httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.fogAuto);
 // v5 keeps manual seconds and converts automatic cycles without losing permission.
 reset();LightingConfig v5;v5.version=5;v5.fogSec=9;v5.fogAutoCount=4;v5.fogAuto=1;v5.blind=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v5),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==7&&lightingAmbientConfig.fogAuto&&lightingAmbientConfig.blind&&lightingFogSec==9&&lightingAmbientConfig.fogAutoCount==20);
 server.args={{"fogSec","3"},{"fogAutoSec","2"}};httpFfLightingUpdate();assert(server.status==200&&lightingFogSec==3&&lightingAmbientConfig.fogAutoCount==10);
 server.args={{"fogCount","75"},{"fogSec","3"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"fogCount","76"}};httpFfLightingUpdate();assert(server.status==400);
 // v6 manual count migrates back to whole seconds, rounded up and clamped.
 reset();LightingConfig v6;v6.version=6;v6.fogSec=17;v6.fogAutoCount=13;v6.fogAuto=1;v6.fogCooldown=2;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v6),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==7&&lightingFogSec==4&&lightingAmbientConfig.fogAutoCount==13&&lightingAmbientConfig.fogAuto&&lightingAmbientConfig.fogCooldown==2);
 auto manualCfg=lightingConfigSnapshot();manualCfg.fog=1;manualCfg.fogSec=2;assert(lightingConfigSave(manualCfg));
 fogTemplate();lightingStrobeFireFog(lightingState.strobe);assert(lightingState.strobe.fogEdges==20);
 lightingService();assert(lightingState.strobe.fogOn);
 // Artificially slow successful sends extend past nominal duration, but
 // original manual seconds+3s guard still stops rather than indefinitely running.
 for(int step=1;step<=6;++step){now=100+1000*step;fogTemplate();lightingService();}
 assert(!lightingState.strobe.fogEdges&&!lightingState.strobe.fogOn);
 // Read-only 39B decoder: physical routes are separate, checksum/counter
 // continuity and both SNA values cannot produce a valid warning.
 reset();LightingConfig integrated;integrated.blind=1;integrated.fogAuto=1;assert(lightingConfigSave(integrated));
 for(int i=0;i<3;i++){now+=50;blindFrame(1,0,i,P4_BODY);lightingService();}
 assert(lightingAutomation.blind[P4_BODY].frames==3&&!lightingBlindFreshPure(lightingAutomation.blind[P4_PARTY],now));
 now+=50;blindFrame(1,0,0,P4_PARTY,false);
 assert(!lightingBlindFreshPure(lightingAutomation.blind[P4_PARTY],now));
 for(int i=1;i<=3;i++){now+=50;blindFrame(1,3,i);lightingService();}
 assert(lightingBlindWarningPure(lightingAutomation.blind[P4_PARTY],now));
 auto blindMs=lightingAutomation.blind[P4_PARTY].ms;now+=40;blindFrame(1,3,3);
 assert(lightingAutomation.blind[P4_PARTY].ms==blindMs);
 now+=50;blindFrame(3,3,4);assert(!lightingBlindFreshPure(lightingAutomation.blind[P4_PARTY],now));
 now+=50;blindFrame(0,2,5);assert(lightingBlindWarningPure(lightingAutomation.blind[P4_PARTY],now));
 // Both build modes permit scoped blind output after explicit opt-in.
 ambientScopedCar();lightingService();
 now+=300;blindFrame(0,2,6);ambientScopedCar();now+=5;lightingService();
 assert(lightingState.ambAppliedOwner==LightingAmbientOwner::Blind&&sent.back().can_id==0x679&&
   lightingAmbientZonesPure(sent.back().data)==LIGHTING_AMBIENT_ZONE_RIGHT);
 now+=510;lightingService();assert(!lightingBlindFreshPure(lightingAutomation.blind[P4_PARTY],now));
 // All six named bits, preserve non-target fields, and independent side/SNA decoding.
 assert(lightingAmbientBlindZonesPure(true,1,0)==0x11);
 assert(lightingAmbientBlindZonesPure(true,0,2)==0x22);
 assert(lightingAmbientBlindZonesPure(true,2,1)==0x33);
 assert(lightingAmbientBlindZonesPure(true,3,1)==0x22);
 assert(lightingAmbientBlindZonesPure(false,1,1)==0);
 for(uint8_t zones=0;zones<64;++zones){
   uint8_t d[7]={0x0a,17,34,51,80,7,0xfe};
   lightingAmbientSetZonesPure(d,zones);
   assert(lightingAmbientZonesPure(d)==zones&&(d[5]&7)==7&&(d[6]&0xfe)==0xfe);
 }
 // Run the actual production service with a compatible full OEM template.
 // No message (including restore) may target the rear doors.
 reset();assert(lightingConfigSave(integrated));
 uint8_t k=0;
 auto scopedTick=[&](uint8_t left,uint8_t right,uint8_t zones=0x3f,uint8_t level=80,uint8_t mode=0x0a){
   now+=295;blindFrame(left,right,k++&15);ambientScopedCar(zones,level,mode);
   now+=5;lightingService();
 };
 auto scopedExpect=[&](uint8_t zones,bool restore,uint8_t owned){
   assert(!sent.empty()&&sent.back().can_id==0x679);
   auto &f=sent.back();
   assert(lightingAmbientZonesPure(f.data)==zones&&!(zones&0x0c));
   assert((f.data[5]&7)==6&&(f.data[6]&0xfe)==0xa0);
   assert(f.data[1]==(restore?17:255)&&f.data[2]==(restore?34:0)&&f.data[3]==(restore?51:0));
   assert(f.data[4]==(restore?80:60));
   assert(lightingState.ambBlindAppliedZones==owned);
 };
 scopedTick(1,0);scopedTick(1,0);assert(sent.empty());
 scopedTick(1,0);scopedExpect(0x11,false,0x11);
 scopedTick(1,2);scopedExpect(0x33,false,0x33);
 // The full OEM write already addresses the cleared side. Do not waste a
 // follow window restoring it: reassert the still-warned right side immediately.
 scopedTick(0,2);scopedExpect(0x22,false,0x22);
 // A partial OEM frame addresses only the left. Right has an independent
 // baseline; a failed explicit release must not clear queued ownership.
 txSuccess=false;scopedTick(0,0,0x11);scopedExpect(0x22,true,0x22);
 txSuccess=true;scopedTick(0,0,0x11);scopedExpect(0x22,true,0);
 // OEM OFF and SNA brightness fail closed. Partial OEM frames can build a
 // complete individual side baseline across multiple frames.
 n=sent.size();scopedTick(1,0,0x3f,80,0x08);assert(sent.size()==n);
 scopedTick(1,0,0x3f,127);assert(sent.size()==n);
 scopedTick(1,0,0x01);assert(sent.size()==n);
 scopedTick(1,0,0x10);scopedExpect(0x11,false,0x11);
 // Absolute brightness is not reduced by a low valid OEM brightness.
 scopedTick(1,0,0x11,5);scopedExpect(0x11,false,0x11);
 // With disabled config, OEM refresh relinquishes a zone or restore is
 // scoped to its actual cached original color if OEM refreshes another zone.
 auto disabled=integrated;disabled.blind=0;assert(lightingConfigSave(disabled));
 now+=295;ambientScopedCar(0x22);now+=5;lightingService();
 assert(lightingAmbientZonesPure(sent.back().data)==0x11&&sent.back().data[4]==5&&!lightingState.ambBlindAppliedZones);
 // OEM stops streaming: no free-run, ownership expires in bounded time.
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(0,1);scopedTick(0,1);scopedTick(0,1);scopedExpect(0x22,false,0x22);
 n=sent.size();now+=1600;lightingService();assert(sent.size()==n&&!lightingState.ambBlindAppliedZones);
 // Runtime capability loss and missing explicit opt-in never produce a warning write.
 for(int blocked=0;blocked<3;++blocked){
   reset();auto cfg=integrated;cfg.blind=blocked!=0;assert(lightingConfigSave(cfg));k=0;
   if(blocked==1)bodyProfileSupported=false;if(blocked==2)vehicleProfileSetupMode=true;
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);assert(sent.empty());
 }
 // Independent scoped effect arbitration and exact per-zone baseline colors.
 LightingAmbientZoneEngine zones{};
 uint8_t leftBase[7]={0x0a,17,34,51,35,6,0xa0},rightBase[7]={0x0a,80,90,100,70,6,0xa0};
 lightingAmbientSetZonesPure(leftBase,0x11);lightingAmbientSetZonesPure(rightBase,0x22);
 lightingZoneObserve(zones,leftBase,100);lightingZoneObserve(zones,rightBase,200);
 LightingAmbientIntent layers[3]={{LightingAmbientOwner::Blind,0x11,255,0,0,60,false},
    {LightingAmbientOwner::Turn,0x33,0,255,0,70,false},{LightingAmbientOwner::ApEnter,0x33,0,0,255,40,false}};
 auto plan=lightingZonePlan(zones,layers,205);assert(plan.zones==0x11&&plan.owner==LightingAmbientOwner::Blind&&plan.frame[4]==60);
 assert(lightingZoneAccept(zones,plan));
 plan=lightingZonePlan(zones,layers,210);assert(plan.zones==0x22&&plan.owner==LightingAmbientOwner::Turn);
 assert(lightingZoneAccept(zones,plan));
 // No warning or turn: lower-priority AP can take over only available zones.
 layers[0]={};layers[1]={};plan=lightingZonePlan(zones,layers,220);assert(plan.zones==0x33&&plan.owner==LightingAmbientOwner::ApEnter);
 assert(lightingZoneAccept(zones,plan));
 // Restore separate OEM colors; don't guess global original colors.
 layers[2]={};plan=lightingZonePlan(zones,layers,230);
 auto checkRestore=[&](const LightingAmbientZonePlan &p){
   assert(p.owner==LightingAmbientOwner::None);
   assert((p.zones==0x11&&p.frame[1]==17&&p.frame[4]==35)||(p.zones==0x22&&p.frame[1]==80&&p.frame[4]==70));
 };
 checkRestore(plan);uint8_t firstRestore=plan.zones;assert(lightingZoneAccept(zones,plan));
 plan=lightingZonePlan(zones,layers,240);checkRestore(plan);assert(plan.zones!=firstRestore);
 // Race: newer OEM observation must invalidate this prepared plan.
 lightingZoneObserve(zones,plan.zones==0x11?leftBase:rightBase,241);assert(!lightingZoneAccept(zones,plan));
 assert(!lightingZoneOwnerMask(zones,LightingAmbientOwner::ApEnter));
 // Shared runtime: a scoped AP transition, then left blind warning, with
 // a turn effect allowed only on non-warning zones when a partial OEM
 // update does not overwrite the already enqueued warning.
 if(lightingBenchOutput){
   reset();auto all=integrated;all.ambient=1;all.apEnter=1;assert(lightingConfigSave(all));k=0;
   apSample(1);scopedTick(0,0);scopedTick(0,0);
   apSample(3);lightingService();scopedTick(0,0);
   assert(lightingState.ambScopedActive&&lightingZoneOwnerMask(lightingState.ambZones,LightingAmbientOwner::ApEnter)==0x3f);
   scopedTick(1,0);assert(lightingState.ambBlindAppliedZones==0x11);
   // lower-priority effect gets only other zones; original left warning not refreshed.
   now+=50;uint8_t turnData[7]={0x10};lightingObserve(P4_BODY,0x3e2,7,turnData,canTxBarrierState.epoch,now);
   scopedTick(1,0,0x22);
   assert(lightingState.ambBlindAppliedZones==0x11);
   assert(lightingZoneOwnerMask(lightingState.ambZones,LightingAmbientOwner::Turn)!=0);
   assert(!(lightingAmbientZonesPure(sent.back().data)&0x11));
   n=sent.size();now+=20;ambientScopedCar();now+=5;lightingService();
   assert(sent.size()==n&&!lightingState.ambBlindAppliedZones);
 }
 // Detection stays independent of brake/accelerator. 60 -> 50 km/h over
 // 500 ms is above 5 m/s^2. Only one trigger, even if the service is called repeatedly.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;apSample(1);
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingAutomation.decel.events==1&&lightingAutomation.decel.decelX10>=50);
 assert(lightingState.strobe.fogAutomatic);
 assert(sent.size()==1&&sent.back().can_id==0x273);
 n=sent.size();lightingService();assert(sent.size()==n);
 // Sustained speed and fresh template: complete exactly 30 cycles, no
 // new light-on edge after quota exhaustion; no replay from the same detection.
 for(int i=6;i<=65;i++){
   now=100+100*i;fresh();fogTemplate();speedFrame(5000,i);lightingService();
 }
 assert(lightingAutomation.decel.events==1&&!lightingState.strobe.fogAutomatic);
 n=sent.size();now+=100;fresh();fogTemplate();speedFrame(5000,66);lightingService();assert(sent.size()==n);
 // Real separated deceleration episodes stack, retain phase and continue
 // past the old six-second deadline. At most 75 outstanding complete cycles.
 reset();auto stackCfg=integrated;stackCfg.fogCooldown=1;assert(lightingConfigSave(stackCfg));gear118Raw=4;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingState.strobe.fogEdges==59);
 bool stacked=false;
 for(int i=6;i<=23;++i){
   now=100+100*i;fresh();fogTemplate();speedFrame(i<=18?5000:5000-200*(i-18),i);
   const auto oldEdges=lightingState.strobe.fogEdges;
   lightingService();
   if(lightingAutomation.decel.events==2&&!stacked){
     assert(lightingState.strobe.fogEdges>oldEdges);stacked=true;
   }
 }
 assert(stacked&&lightingAutomation.decel.events==2);
 for(int i=24;i<=65;++i){now=100+100*i;fresh();fogTemplate();speedFrame(4000,i);lightingService();}
 assert(lightingState.strobe.fogAutomatic&&lightingState.strobe.fogEdges>0);
 for(int i=66;i<=125;++i){now=100+100*i;fresh();fogTemplate();speedFrame(4000,i);lightingService();}
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges&&sent.size()==120);
 for(size_t i=0;i<sent.size();++i)assert(bool(sent[i].data[2]&0x80u)==(i%2==0));
 // Saturation preserves half-cycle parity; additions never reset cadence or watchdog.
 reset();assert(lightingConfigSave(stackCfg));fogTemplate();auto &quota=lightingState.strobe;
 lightingStrobeStartAutoFog(quota,now,30);quota.fogEdges=59;quota.fogOn=true;quota.fogAttempted=true;quota.fogAttemptMs=now;auto progress=quota.fogProgressMs;
 lightingStrobeStartAutoFog(quota,now,30);lightingStrobeStartAutoFog(quota,now,30);
 assert(quota.fogEdges==149&&quota.fogOn&&quota.fogAttempted&&quota.fogProgressMs==progress);
 // Stalled sends cannot spin forever, even when fresh OEM data continues.
 reset();assert(lightingConfigSave(stackCfg));gear118Raw=4;txSuccess=false;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingState.strobe.fogEdges==60);
 for(int i=6;i<=56;++i){now=100+100*i;fresh();fogTemplate();speedFrame(5000,i);lightingService();}
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);txSuccess=true;
 // Ordinary braking, low initial speed, jumped samples and wrong-bus frames
 // are rejected as events. A counter duplicate never refreshes speed.
 for(int scenario=0;scenario<5;++scenario){
   reset();assert(lightingConfigSave(integrated));gear118Raw=4;
   for(int i=0;i<=5;++i){
     now=100+100*i;fresh();fogTemplate();
     const int sp=scenario==0?6000-80*i:scenario==1?3000-200*i:scenario==2?(i<5?6000:0):6000-200*i;
     speedFrame(sp,i,scenario==3?P4_BODY:P4_PARTY,scenario!=4);lightingService();
   }
   assert(lightingAutomation.decel.events==0&&!lightingState.strobe.fogAutomatic&&sent.empty());
 }
 reset();assert(lightingConfigSave(integrated));speedFrame(6000,1);auto speedMs=lightingAutomation.decel.rawMs;
 now+=100;speedFrame(6000,1);assert(lightingAutomation.decel.rawMs==speedMs);
 now+=201;assert(!lightingDecelFresh(lightingAutomation.decel,now));
 // In either build, automatic strobe never overrides a genuine
 // OEM ON; missed/rejected events are not queued for later replay.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogOemOn();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingAutomation.decel.events==1&&!lightingState.strobe.fogAutomatic&&sent.empty());
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());
 // Cancel automatic actuation on stale speed; release only a previously
 // owned light using a fresh template, and never continue after recovery.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
 now+=250;fresh();fogTemplate();lightingService();
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);
 assert(sent.size()==2&&!(sent.back().data[2]&0x80u));
 n=sent.size();canTxBarrierState.epoch++;lightingService();assert(sent.size()==n);
 // Successful disable, corrupt speed and active OEM takeover stop the
 // automatic owner; no synthetic OFF against a genuine OEM ON.
 for(int cancel=0;cancel<3;++cancel){
   reset();assert(lightingConfigSave(integrated));gear118Raw=4;
   for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
   assert(sent.size()==1&&lightingState.strobe.fogAutomatic);
   now+=100;fresh();
   if(cancel==0){auto cfg=integrated;cfg.fogAuto=0;assert(lightingConfigSave(cfg));fogTemplate();}
   else if(cancel==1){fogTemplate();speedFrame(4800,6,P4_PARTY,false);}
   else{fogOemOn();speedFrame(4800,6);}
   lightingService();assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);
   if(cancel==2)assert(sent.size()==1);else assert(sent.size()==2&&!(sent.back().data[2]&0x80u));
 }
 // No template at trigger time: consume event, do not replay later.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingAutomation.decel.events==1&&sent.empty());
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());
 // Default OFF, unsupported profile and profile setup prohibit automatic output.
 for(int blocked=0;blocked<3;++blocked){
   reset();auto cfg=integrated;cfg.fogAuto=blocked!=0;assert(lightingConfigSave(cfg));gear118Raw=4;
   if(blocked==1)bodyProfileSupported=false;if(blocked==2)vehicleProfileSetupMode=true;
   for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
   assert(sent.empty()&&!lightingState.strobe.fogAutomatic);
 }
 // Passive diagnostics are read-only even with bench output compiled in.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;passive=true;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();speedFrame(6000-200*i,i);lightingService();}
 assert(lightingAutomation.decel.events==1&&sent.empty());passive=false;
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());

}
