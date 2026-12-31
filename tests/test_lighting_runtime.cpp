#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <map>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0,ESP_ERR_TIMEOUT=0x107;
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
int ambientError=ESP_OK;
void (*onAmbientSend)()=nullptr;
int p4CanSendFrame(const CanFrame*f){
 assert(held);
 sent.push_back(*f);
 if(f->can_id==0x679){
   if(onAmbientSend)onAmbientSend();
   if(ambientError!=ESP_OK)return ambientError;
 }
 return txSuccess?0:-1;
}
bool writeOk=true;
volatile bool eapNrPriorityHold=false;
std::map<std::string,uint32_t> nvs;
std::map<std::string,std::vector<uint8_t>> blobs;
static std::string failWriteKey;
struct Preferences{
 size_t putUChar(const char*k,uint8_t v){return putUInt(k,v)?1:0;}
 uint8_t getUChar(const char*k,uint8_t v){return uint8_t(getUInt(k,v));}
 bool begin(const char*,bool){return true;}
 bool isKey(const char*k){return blobs.count(k)||nvs.count(k);}
 size_t getBytesLength(const char*k){return blobs.count(k)?blobs[k].size():0;}
 size_t getBytes(const char*k,void*out,size_t n){if(getBytesLength(k)!=n)return 0;memcpy(out,blobs[k].data(),n);return n;}
 size_t putBytes(const char*k,const void*in,size_t n){if(!writeOk||failWriteKey==k)return 0;auto p=(const uint8_t*)in;blobs[k]={p,p+n};return n;}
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
 d[0]=uint8_t(0x02u+0x57u+d[1]+d[2]+d[3]+d[4]+d[5]+d[6]+d[7]);if(!checksum)d[0]^=1;
 lightingObserve(bus,0x257,8,d,canTxBarrierState.epoch,now);
}
void accelFrame(int value,int counter,uint8_t bus=P4_CHASSIS,int gear=4,bool checksum=true,int dlc=8){
 const unsigned raw=unsigned(value)&4095u;
 uint8_t d[8]={0x19,uint8_t(counter&15),uint8_t(gear<<5),0,0,0,uint8_t(raw<<4),uint8_t(raw>>4)};
 for(int i=1;i<8;i++)d[0]+=d[i];
 if(!checksum)d[0]^=1;
 lightingObserve(bus,0x118,dlc,d,canTxBarrierState.epoch,now);
}
// Fill a 100 ms service interval with nominal 10 ms DI_systemStatus samples.
void fogMotion(int speed,int i,int accel=0,bool onset=false){
 const auto end=now;
 for(int k=i?9:0;k>=0;--k){
   now=end-10*k;
   if(!k)speedFrame(speed,i);
   accelFrame(onset&&k?0:accel,10*i-k);
 }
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
void body(){uint8_t d[8]={0xf1,0x09,0x20,0xa1,0x42,0xa9,0x35,0};d[7]=teslaAdditiveChecksumPure(0x3e9,d);lightingObserve(0,0x3e9,8,d,3,now);}
uint8_t brakeCounter=0;
void pedal(bool pressed,bool hard){
 uint8_t e[8]={};e[1]=++brakeCounter&15u;e[2]=pressed?0x20:0;e[3]=pressed?0x40:0x20;
 unsigned sum=0x46;for(int i=1;i<8;++i)sum+=e[i];e[0]=uint8_t(sum);
 lightingObserve(P4_CHASSIS,0x145,8,e,3,now);
 uint8_t d[8]={};d[2]=pressed?2:1;d[3]=hard?81:0;lightingObserve(P4_CHASSIS,0x39d,5,d,3,now);
}
void reset(){lightingAutomation={};lightingCommittedConfig={};lightingConfigOk=true;lightingConfigBaseKnown=true;testVehicleProfile=VEHICLE_MODEL_Y_LEGACY;vehicleProfileSetupMode=vehicleProfileNvsError=false;bodyProfileSupported=true;lightingState={};bodySwitchArbiter={};brakeCounter=0;nvs.clear();blobs.clear();sent.clear();now=100;gear118Raw=4;nagCtx.vehicleSpeedRaw=1000;fresh();gateAPActive=true;lightingBrakeMode=0;lightingHighStrobePermission=lightingRearFogPermission=false;canTxAdministrativeHold=false;activeTurnSignalVariant=1;txSuccess=ready=true;passive=false;activeTurn=0;canTxBarrierState.epoch=3;}
void rawStalk(uint8_t dir,uint8_t counter){uint8_t d[4]={0,uint8_t(0xc0u|(dir<<4)|counter),0xb0,0x31};d[0]=leftStalkChecksumPure(d,counter);lightingObserve(0,0x249,4,d,3,now);}
void scroll(bool held,uint8_t mux=1,uint8_t bus=0){uint8_t d[8]={mux,uint8_t(held?0x20:0),uint8_t(held?0x3f:0),0,0,0,0,0x80};lightingObserve(bus,0x3c2,8,d,3,now);}
void fogTemplate(){uint8_t d[8]={0x54,0x23,0x11,0x87,0x42,0x98,0xba,0xdc};lightingObserve(0,0x273,8,d,3,now);}
void armHigh(){rawStalk(0,0);for(uint8_t i=0;i<3;i++){now+=100;rawStalk(1,2*i+1);if(i<2){now+=100;rawStalk(0,2*i+2);}}}
int main(){
 size_t n=0;
 // Byte 1 existed in older v9 records. Keep the layout and ignore the flag.
 reset();LightingConfig saved;saved.version=9;saved.apBeam=1;saved.fogAuto=1;saved.blind=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&saved),sizeof(saved)));
 lightingSettingsLoad();auto oldLayout=lightingConfigSnapshot();
 assert(lightingConfigOk&&!oldLayout.apBeam&&oldLayout.fogAuto&&oldLayout.blind);
 assert(lightingConfigSave(oldLayout));
 LightingConfig persisted;size_t loaded=0;
 assert(configtxn::load("features",lightingConfigKeys,reinterpret_cast<uint8_t*>(&persisted),sizeof(persisted),loaded)==configtxn::Result::Valid);
 assert(loaded==36&&!persisted.apBeam&&persisted.fogAuto&&persisted.blind);
 body();stalk(0);stalk(2);lightingService();assert(sent.empty());
 // Dynamic brake: agreeing pedal signals, OEM lamp, D and >8 km/h.
 reset();assert(lightingSettingsSave(1));body();pedal(true,false);lightingService();assert(sent.size()==1);
 assert(sent.back().data[0]==0xf1&&sent.back().data[1]==0x09&&sent.back().data[3]==0xa1&&(sent.back().data[2]&0x40));
 now+=20;body();pedal(false,false);lightingService();assert((sent.back().data[2]&0x40)==0);
 n=sent.size();now+=20;body();fresh();nagCtx.vehicleSpeedRaw=600;pedal(true,false);lightingService();assert(sent.size()==n);
 now+=20;body();fresh();nagCtx.vehicleSpeedRaw=601;pedal(true,false);lightingService();assert(sent.size()==n+1);
 now+=20;body();fresh();gear118Raw=2;pedal(true,false);lightingService();assert(!lightingState.brakeDecision.requested&&(sent.back().data[2]&0x40)==0);
 now+=20;body();fresh();gear118Raw=4;pedal(true,false);lightingService();assert(lightingState.brakeDecision.requested);
 now+=301;fresh();body();lightingService();assert(!lightingState.brakeDecision.requested&&(sent.back().data[2]&0x40)==0);
 reset();assert(lightingSettingsSave(2));body();pedal(true,true);lightingService();assert(sent.empty());
 n=sent.size();passive=true;now+=20;lightingService();assert(sent.size()==n);passive=false;ready=false;lightingService();assert(sent.size()==n);ready=true;
 canTxBarrierState.epoch++;lightingService();assert(sent.size()==n&&!lightingState.body.valid);
 // Reject malformed frames and ignore ordinary stalk pushes.
 reset();uint8_t bad[8]={};lightingObserve(0,0x249,3,bad,3,now);lightingObserve(0,0x249,4,bad,3,now);lightingObserve(0,0x3e9,8,bad,3,now);assert(!lightingState.stalk.valid&&!lightingState.body.valid);
 lightingSettingsSave(0);testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;activeTurnSignalVariant=2;stalk(2);body();lightingService();assert(sent.empty());activeTurnSignalVariant=1;
 // Persistent settings, failed saves and strict API validation.
 assert(lightingSettingsSave(1));lightingBrakeMode=0;lightingSettingsLoad();assert(lightingBrakeMode==1);
 writeOk=false;assert(!lightingSettingsSave(0)&&lightingBrakeMode==0);writeOk=true;
 server.args={{"dynamicBrakeMode","junk"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"apForcedHighBeam","junk"}};httpFfLightingUpdate();assert(server.status==400);
 assert(ffLightingConfigJson().find("apForcedHighBeam")!=std::string::npos);
 httpFfLightingStats();assert(server.status==200);
 // Triple pull only, no output from permission or two pulls; 70ms halves.
 reset();lightingSettingsSave(0,true,false);rawStalk(0,0);lightingService();assert(sent.empty());
 armHigh();assert(lightingState.strobe.high.armed);lightingService();assert(sent.size()==1&&sent.back().can_id==0x249);
 assert((sent.back().data[1]&0x30)==0x10&&sent.back().data[2]==0xb0&&sent.back().data[3]==0x31);
 auto own=sent.back();lightingObserve(0,0x249,4,own.data,3,now+1);assert(lightingState.strobe.high.armed);
 now+=69;lightingService();assert((sent.back().data[1]&0x30)==0x10);
 now++;lightingService();assert((sent.back().data[1]&0x30)==0);
 now+=70;lightingService();assert((sent.back().data[1]&0x30)==0x10);
 // Source stays fresh; a fourth genuine pull beyond the cancel guard stops it.
 now+=600;rawStalk(0,12);now+=50;rawStalk(1,13);assert(!lightingState.strobe.high.armed);lightingService();assert((sent.back().data[1]&0x30)==0);
 // Switch OFF releases the injected PULL; ordinary blinkers keep priority.
 reset();lightingSettingsSave(0,true,false);armHigh();activeTurn=6;lightingService();assert(sent.empty());activeTurn=0;lightingService();assert(sent.size()==1);
 assert(lightingSettingsSave(0,false,false));n=sent.size();now+=20;lightingService();assert(sent.size()==n&&!lightingState.strobe.release);
 // Failed enqueue consumes neither level nor counter; a later service tick retries.
 reset();lightingSettingsSave(0,true,false);armHigh();txSuccess=false;lightingService();n=sent.size();const uint8_t c=lightingState.stalk.counter;
 now+=5;lightingService();assert(sent.size()==n+1&&lightingState.stalk.counter==c);now+=15;txSuccess=true;lightingService();assert(sent.size()==n+2);
 assert(sent.back().data[0]==leftStalkChecksumPure(sent.back().data,sent.back().data[1]&15));
 // Rear fog: no auto-run on permission/held startup, MUX1 gesture only, 20 flashes.
 reset();lightingSettingsSave(0,false,true);assert(lightingSecsSave(6,4));assert(lightingFogTriggerSave(0));fogTemplate();scroll(true);lightingService();assert(sent.empty());scroll(false);scroll(true,0);scroll(true,1,1);assert(lightingState.strobe.fogEdges==0);
 scroll(true);assert(lightingState.strobe.fogEdges==40);lightingService();assert(sent.size()==1);
 assert(sent.back().can_id==0x273&&sent.back().bus==0&&(sent.back().data[2]&0x80));
 for(int edge=1;edge<40;edge++){now+=100;fogTemplate();scroll(true);lightingService();assert(sent.size()==size_t(edge+1));}
 assert(lightingState.strobe.fogEdges==0&&!lightingState.strobe.fogOn);
 for(auto &f:sent){assert(f.can_id==0x273&&f.data[0]==0x54&&f.data[1]==0x23&&(f.data[2]&0x7f)==0x11&&f.data[7]==0xdc);}
 n=sent.size();now+=100;scroll(true);lightingService();assert(sent.size()==n);scroll(false);scroll(true);assert(lightingState.strobe.fogEdges==40);
 // OFF sends one final dark level. Bad templates and transport holds never send.
 lightingService();assert(lightingState.strobe.fogOn);lightingSettingsSave(0);now+=100;lightingService();assert(!lightingState.strobe.fogOn&&!lightingState.strobe.fogRelease);
 // A failed write cancels future flashes but must still release the owned ON edge.
 for(int failure=0;failure<5;++failure){
   reset();assert(lightingSettingsSave(0,false,true));assert(lightingFogTriggerSave(0));fogTemplate();scroll(false);scroll(true);lightingService();
   assert(lightingState.strobe.fogOn);n=sent.size();
   writeOk=false;assert(!lightingSettingsSave(0));writeOk=true;
   assert(!lightingConfigOk&&!lightingState.strobe.fogEdges&&lightingState.strobe.fogRelease);
   if(failure==1)now+=1600;
   if(failure==2)canTxBarrierState.epoch++;
   if(failure==4){
     uint8_t originalOn[8]={0x54,0x23,0x91,0x87,0x42,0x98,0xba,0xdc};
     now+=250;lightingObserve(0,0x273,8,originalOn,3,now);
     assert(lightingState.strobe.fog.data[2]&0x80u);
   }
   if(failure==3){
     txSuccess=false;now+=100;lightingService();txSuccess=true;
     assert(lightingState.strobe.fogRelease&&lightingState.strobe.fogOn);
     n=sent.size();
   }
   now+=100;lightingService();
   if(failure==0||failure==3)assert(sent.size()==n+1&&sent.back().can_id==0x273&&!(sent.back().data[2]&0x80u));
   else assert(sent.size()==n);
   n=sent.size();now+=100;lightingService();assert(sent.size()==n&&!lightingState.strobe.fogRelease);
 }
 reset();lightingSettingsSave(0,true,true);armHigh();passive=true;lightingService();assert(sent.empty()&&!lightingState.strobe.high.armed);passive=false;
 lightingSettingsSave(0,true,true);armHigh();canTxBarrierState.epoch++;lightingService();assert(sent.empty());
 // Independent input routing: Juniper has a turn stalk but a high-beam button.
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_Y_JUNIPER,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_BUTTON);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_3_HIGHLAND,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_BUTTON);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_Y_LEGACY,VEHICLE_TOPOLOGY_TRIPLE_STANDARD)==HIGH_BEAM_INPUT_STALK);
 assert(vehicleProfileHighBeamInput(VEHICLE_MODEL_YL,VEHICLE_TOPOLOGY_TRIPLE_YL)==HIGH_BEAM_INPUT_NONE);
 reset();testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;
 auto button=[&](bool down){uint8_t d[8]={1,0,0,0,0,uint8_t(down?0x80:0),0,0};lightingObserve(P4_BODY,0x3c2,8,d,3,now);};
 body();button(false);now+=100;fresh();button(true);lightingService();assert(sent.empty());
 // Dedicated strobe gestures continue to work on button profiles.
 assert(lightingSettingsSave(0,true,false));assert(lightingHighTriggerSave(1));
 for(int i=0;i<6;++i){now+=100;fresh();button(i!=0);lightingService();}
 assert(lightingState.strobe.high.armed&&!sent.empty());
 for(const auto &f:sent)assert(f.can_id==0x3c2);
 // Persist both strobe permissions without restoring a running gesture.
 reset();assert(lightingSettingsSave(1,true,true));lightingHighStrobePermission=lightingRearFogPermission=false;lightingBrakeMode=0;lightingSettingsLoad();
 assert(lightingBrakeMode==1&&lightingHighStrobePermission&&lightingRearFogPermission&&!lightingState.strobe.high.armed);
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
 reset();lightingSettingsSave(0,true,false);armHigh();lightingService();
 n=sent.size();now+=201;lightingService();assert(sent.size()==n&&!lightingState.strobe.high.armed);
 reset();nvs["highTrig"]=2;lightingSettingsLoad();assert(lightingHighTrigger==0&&!lightingHighStrobePermission);

 // Retain original legacy-bit regression, now using actual runtime decode.
 for(int lite=0;lite<2;++lite)for(unsigned v=0;v<32;++v){
   reset();nvs[lite?"lightingLite":"lighting"]=0x100u|v;
   lightingSettingsLoad();const auto mode=(v>>1)&3;
   assert(lightingHighStrobePermission==(lite&&mode<=2&&(v&8)));
   assert(lightingRearFogPermission==(lite&&mode<=2&&(v&16)));
   assert(lightingBrakeMode==(mode==1?1:0));
 }

 // Earlier modes never opt in to the new hard-press behavior.
 for(uint8_t version:{1,7,8}){
   reset();LightingConfig old;old.version=version;old.brakeMode=2;old.apBeam=1;old.high=1;old.fog=1;
   const size_t size=version==1?18:sizeof(old);
   assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&old),size));
   lightingSettingsLoad();assert(lightingConfigOk&&lightingBrakeMode==0&&lightingHighStrobePermission&&lightingRearFogPermission);
   const auto before=blobs;
   server.args={{"dynamicBrakeMode","3"},{"rearFogStrobe","0"}};httpFfLightingUpdate();
   assert(server.status==400&&blobs==before&&lightingRearFogPermission);
   server.args={{"dynamicBrakeMode","2"}};httpFfLightingUpdate();assert(server.status==200);
   lightingSettingsLoad();assert(lightingBrakeMode==2&&lightingRearFogPermission);
   httpFfLightingStats();assert(server.status==200);
   assert(lightingSettingsSave(1,true,true));lightingSettingsLoad();assert(lightingBrakeMode==1);
 }

 // Applied ESP alone, with an invalid pressure sentinel excluded.
 auto espOnly=[&](uint8_t pressure){
   uint8_t e[8]={0,uint8_t(++brakeCounter&15u),0x20,0x40,0,pressure};
   unsigned sum=0x46u;for(int i=1;i<8;i++)sum+=e[i];e[0]=uint8_t(sum);
   lightingObserve(P4_CHASSIS,0x145,8,e,3,now);
 };
 reset();assert(lightingSettingsSave(2));body();espOnly(67);lightingService();assert(sent.empty());
 now+=20;espOnly(255);lightingService();assert(sent.empty());
 now+=20;espOnly(68);lightingService();assert(sent.size()==1&&(sent.back().data[2]&0x40));
 now+=200;fresh();body();espOnly(68);lightingService();assert(lightingState.brakeDecision.hardTrigger);
 for(int i=0;i<6;++i){
   now+=200;fresh();body();pedal(false,false);lightingService();
   assert(lightingState.brakeDecision.requested==(i<5));
   assert(bool(sent.back().data[2]&0x40)==(i<5));
 }
 reset();assert(lightingSettingsSave(1));body();espOnly(0);lightingService();
 assert(lightingState.brakeDecision.requested);
 assert(lightingSettingsSave(0));now+=20;fresh();lightingService();
 assert(sent.size()==2&&!(sent.back().data[2]&0x40)&&!lightingState.dynSent);
 // IBST-only light mode needs native lamp feedback. Hard mode can use acceleration.
 uint8_t ib[3]={0,0,2},lamp[1]={1};
 reset();assert(lightingSettingsSave(1));body();
 lightingObserve(P4_CHASSIS,0x39d,3,ib,3,now);lightingService();assert(sent.empty());
 lightingObserve(P4_BODY,0x3e2,1,lamp,3,now);lightingService();assert(sent.size()==1);
 reset();assert(lightingSettingsSave(2));body();
 lightingObserve(P4_CHASSIS,0x39d,3,ib,3,now);
 auto acceleration=[&](int value,uint8_t counter,bool corrupt){
   const unsigned raw=unsigned(value)&4095u;
   uint8_t d[8]={0,counter,0x80,0,0,0,uint8_t(raw<<4),uint8_t(raw>>4)};
   unsigned sum=0x19u;for(int i=1;i<8;i++)sum+=d[i];d[0]=uint8_t(sum)^corrupt;
   lightingObserve(P4_CHASSIS,0x118,8,d,3,now);
 };
 acceleration(-2048,1,false);lightingService();assert(sent.empty());
 acceleration(-450,2,true);lightingService();assert(sent.empty());
 acceleration(-450,3,false);lightingService();assert(sent.size()==1&&(sent.back().data[2]&0x40));
 now+=301;fresh();body();lightingService();assert(!lightingState.brakeDecision.requested&&!(sent.back().data[2]&0x40));
 reset();assert(lightingSettingsSave(2));body();espOnly(68);lightingService();
 now+=20;fresh();gear118Raw=2;body();lightingService();assert(!lightingState.brakeContext.holding);
 now+=20;fresh();gear118Raw=4;body();pedal(false,false);lightingService();assert(!lightingState.brakeDecision.requested);

 // Missing records use the new night default. Existing explicit brightness stays unchanged.
 reset();lightingSettingsLoad();assert(lightingConfigSnapshot().blindNight==60&&lightingConfigSnapshot().blindClearTicks==20&&lightingConfigSnapshot().blindHoldTicks==20);
 LightingConfig oldNight;oldNight.blindNight=40;
 assert(lightingConfigSave(oldNight));lightingSettingsLoad();
 assert(lightingConfigSnapshot().blindNight==40);
 // v10 reserved bytes must never be interpreted as the new timing settings.
 reset();LightingConfig v10;v10.version=10;v10.blind=1;v10.blindClearTicks=99;v10.blindHoldTicks=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v10),sizeof(v10)));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.blind&&lightingAmbientConfig.version==11);
 assert(lightingAmbientConfig.blindClearTicks==20&&lightingAmbientConfig.blindHoldTicks==20);
 // Allow equal limits including default and maximum; retain atomic save.
 server.args={{"blindClearTicks","6"},{"blindHoldTicks","8"}};httpFfLightingUpdate();assert(server.status==200);
 lightingSettingsLoad();assert(lightingAmbientConfig.blindClearTicks==6&&lightingAmbientConfig.blindHoldTicks==8);
 server.args={{"blindHoldTicks","5"}};httpFfLightingUpdate();assert(server.status==400&&lightingAmbientConfig.blindHoldTicks==8);
 assert(server.body.find("invalid-blind-timing")!=String::npos);
 server.args={{"ambientHi","80"},{"ambientLo","79"}};httpFfLightingUpdate();assert(server.status==200);
 assert(server.body.find("\"ambientHiMin\":80")!=String::npos&&server.body.find("\"ambientLoMax\":79")!=String::npos);
 assert(server.body.find("\"blindClearMax\":8")!=String::npos&&server.body.find("\"blindHoldMin\":6")!=String::npos);
 assert(server.body.find("\"blindClearMin\":1")!=String::npos&&server.body.find("\"blindHoldMax\":50")!=String::npos);
 server.args={{"ambientLo","80"}};httpFfLightingUpdate();assert(server.status==400&&server.body.find("invalid-ambient-brightness")!=String::npos);
 assert(lightingConfigSnapshot().lo==79);
 server.args={{"blindClearTicks","20"},{"blindHoldTicks","20"}};httpFfLightingUpdate();assert(server.status==200);
 server.args={{"blindClearTicks","50"},{"blindHoldTicks","50"}};httpFfLightingUpdate();assert(server.status==200);
 lightingSettingsLoad();assert(lightingConfigSnapshot().blindClearTicks==50&&lightingConfigSnapshot().blindHoldTicks==50);
 server.args={{"blindHoldTicks","51"}};httpFfLightingUpdate();assert(server.status==400&&lightingConfigSnapshot().blindHoldTicks==50);
 server.args={{"blindClearTicks","0"},{"blindHoldTicks","3"}};httpFfLightingUpdate();assert(server.status==400&&lightingConfigSnapshot().blindClearTicks==50);
 server.args={{"blindClearTicks","1"},{"blindHoldTicks","3"}};httpFfLightingUpdate();assert(server.status==200);
 server.args={{"blindHoldTicks","2"}};httpFfLightingUpdate();assert(server.status==400);
 // Both timers are valid at equality; the hard window still wins if clear starts later.
 LightingBlindSide equalTiming{};
 lightingBlindSideStepPure(equalTiming,LightingBlindEvidence::Warning,100,2000,2000);
 for(uint32_t t=200;t<=2100;t+=100)lightingBlindSideStepPure(equalTiming,LightingBlindEvidence::Clear,t,2000,2000);
 assert(lightingBlindDecisionPure(equalTiming,2100,2000).hold);
 assert(lightingBlindDecisionPure(equalTiming,2101,2000).state==LightingBlindState::Expired);
 // Canonical v1 migration keeps existing settings; all new permissions OFF.
 reset();
 LightingConfig legacy;legacy.version=1;legacy.fogSec=6;legacy.ambient=1;legacy.preset=4;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&legacy),18));
 lightingSettingsLoad();auto migrated=lightingConfigSnapshot();
 assert(lightingConfigOk&&migrated.version==11&&migrated.ambient&&migrated.preset==4);
 assert(!migrated.blind&&migrated.blindNight==60&&migrated.blindScope==BLIND_PANELS);
 server.args={{"blind","1"}};httpFfLightingUpdate();assert(server.status==200&&lightingAmbientConfig.blind);
 // v7 may contain arbitrary data in retired bytes. Never opt existing users into doors.
 reset();LightingConfig old;old.version=7;old.blind=1;old.blindScope=255;old.blindNight=60;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&old),sizeof(old)));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.blindScope==0&&lightingAmbientConfig.blindNight==60&&lightingAmbientConfig.blind);
 server.args={{"blindScope","3"}};httpFfLightingUpdate();assert(server.status==200);
 lightingSettingsLoad();assert(lightingAmbientConfig.blindScope==3);
 for(auto bad:{"4","-1","2x"}){server.args={{"blindScope",bad}};httpFfLightingUpdate();assert(server.status==400&&lightingAmbientConfig.blindScope==3);}
 // Previously enabled AP lighting must stay inactive after upgrade.
 reset();LightingConfig ambientCfg;ambientCfg.reserved[0]=ambientCfg.reserved[1]=1;
 assert(lightingConfigSave(ambientCfg));lightingSettingsLoad();
 assert(!lightingAmbientConfig.reserved[0]&&!lightingAmbientConfig.reserved[1]);
 for(int state:{1,3,1}){
   now+=500;apSample(state);ambientCar();now+=5;lightingService();
   assert(sent.empty()&&!lightingState.ambApplied);
 }
 assert(lightingAmbientChoose(false,true,true)==LightingAmbientOwner::Blind);
 assert(lightingAmbientChoose(false,false,true)==LightingAmbientOwner::Turn);
 assert(lightingAmbientChoose(true,true,true)==LightingAmbientOwner::None);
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

 // V2 migration ignores retired slots, all new fog permissions OFF.
 reset();LightingConfig v2;v2.version=2;v2.fogSec=6;v2.reserved[0]=1;v2.reserved[3]=4;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v2),30));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==11&&!lightingAmbientConfig.reserved[0]&&!lightingAmbientConfig.reserved[3]);
 assert(!lightingAmbientConfig.fogAuto&&lightingAmbientConfig.reservedFogMinKph==10&&lightingAmbientConfig.fogDecelX10==20&&lightingAmbientConfig.fogWindow==2&&lightingAmbientConfig.fogAutoCount==5);
 server.args={{"fogAuto","1"},{"fogDecelX10","50"},{"fogAutoCount","30"},{"fogCooldown","10"}};
 httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.fogAuto);
 server.args={{"fogAutoCount","31"}};httpFfLightingUpdate();assert(server.status==400&&lightingAmbientConfig.fogAutoCount==30);
 server.args={{"fogMinKph","30"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"fogMinKph","30"},{"fogDecelX10","20"}};httpFfLightingUpdate();assert(server.status==400&&lightingAmbientConfig.fogDecelX10==50);
 lightingSettingsLoad();assert(lightingAmbientConfig.reservedFogMinKph==10&&lightingAmbientConfig.fogAutoCount==30);
 server.args={{"fogDecelX10","20"},{"fogWindow","1"}};
 httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();
 assert(lightingAmbientConfig.reservedFogMinKph==10&&lightingAmbientConfig.fogDecelX10==20&&lightingAmbientConfig.fogWindow==1);
 for(const auto &key:{"fogMinKph","fogDecelX10","fogWindow"}){
   server.args={{key,!strcmp(key,"fogMinKph")?"9":!strcmp(key,"fogDecelX10")?"4":"0"}};
   httpFfLightingUpdate();assert(server.status==400);
 }
 server.args={{"fogDecelX10","5"}};httpFfLightingUpdate();assert(server.status==200);
 lightingSettingsLoad();assert(lightingAmbientConfig.fogDecelX10==5);
 server.args={{"fogWindow","5x"}};httpFfLightingUpdate();assert(server.status==400);
 // V3 monitor permission is not carried into new live-output permission.
 reset();LightingConfig v3;v3.version=3;v3.fogSec=6;v3.fogAutoCount=6;v3.blind=1;v3.blindColor=4;v3.blindNight=40;v3.fogAuto=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v3),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==11&&!lightingAmbientConfig.blind&&
   lightingAmbientConfig.blindColor==4&&lightingAmbientConfig.blindNight==40&&!lightingAmbientConfig.fogAuto);
 bodyProfileSupported=false;server.args={{"blind","1"}};httpFfLightingUpdate();assert(server.status==409&&!lightingAmbientConfig.blind);
 bodyProfileSupported=true;httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.blind);
 vehicleProfileSetupMode=true;assert(!lightingBlindAmbientSupported());vehicleProfileSetupMode=false;
 vehicleProfileNvsError=true;assert(!lightingBlindAmbientSupported());vehicleProfileNvsError=false;
 bodyProfileSupported=false;server.args={{"blind","0"}};httpFfLightingUpdate();assert(server.status==200&&!lightingAmbientConfig.blind);
 // v4 retains existing blind permission while clearing legacy fog-monitor permission.
 reset();LightingConfig v4;v4.version=4;v4.fogSec=6;v4.fogAutoCount=6;v4.blind=1;v4.fogAuto=1;v4.reservedFogMinKph=55;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v4),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==11&&lightingAmbientConfig.blind&&
   !lightingAmbientConfig.fogAuto&&lightingAmbientConfig.reservedFogMinKph==55);
 bodyProfileSupported=false;server.args={{"fogAuto","1"}};httpFfLightingUpdate();assert(server.status==409);
 bodyProfileSupported=true;httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.fogAuto);
 // v5 keeps manual seconds and converts automatic cycles without losing permission.
 reset();LightingConfig v5;v5.version=5;v5.fogSec=9;v5.fogAutoCount=4;v5.fogAuto=1;v5.blind=1;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v5),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==11&&lightingAmbientConfig.fogAuto&&lightingAmbientConfig.blind&&lightingFogSec==9&&lightingAmbientConfig.fogAutoCount==20);
 server.args={{"fogSec","3"},{"fogAutoSec","2"}};httpFfLightingUpdate();assert(server.status==200&&lightingFogSec==3&&lightingAmbientConfig.fogAutoCount==10);
 server.args={{"fogCount","75"},{"fogSec","3"}};httpFfLightingUpdate();assert(server.status==400);
 server.args={{"fogCount","76"}};httpFfLightingUpdate();assert(server.status==400);
 // v6 manual count migrates back to whole seconds, rounded up and clamped.
 reset();LightingConfig v6;v6.version=6;v6.fogSec=17;v6.fogAutoCount=13;v6.fogAuto=1;v6.fogCooldown=2;
 assert(configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&v6),36));
 lightingSettingsLoad();assert(lightingConfigOk&&lightingAmbientConfig.version==11&&lightingFogSec==4&&lightingAmbientConfig.fogAutoCount==13&&lightingAmbientConfig.fogAuto&&lightingAmbientConfig.fogCooldown==2);
 auto manualCfg=lightingConfigSnapshot();manualCfg.fog=1;manualCfg.fogSec=2;assert(lightingConfigSave(manualCfg));
 fogTemplate();lightingStrobeFireFog(lightingState.strobe);assert(lightingState.strobe.fogEdges==20);
 lightingService();assert(lightingState.strobe.fogOn);
 // Artificially slow successful sends extend past nominal duration, but
 // original manual seconds+3s guard still stops rather than indefinitely running.
 for(int step=1;step<=6;++step){now=100+1000*step;fogTemplate();lightingService();}
 assert(!lightingState.strobe.fogEdges&&!lightingState.strobe.fogOn);
 // Read-only 39B decoder: physical routes are separate, checksum/counter
 // continuity and both SNA values cannot produce a valid warning.
 reset();LightingConfig integrated;integrated.blindClearTicks=3;integrated.blindHoldTicks=5;integrated.blind=1;integrated.blindScope=BLIND_PANELS;integrated.blindNight=60;integrated.fogAuto=1;assert(lightingConfigSave(integrated));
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
   lightingAmbientZonesPure(sent.back().data)==0x20);
 now+=510;lightingService();assert(!lightingBlindFreshPure(lightingAutomation.blind[P4_PARTY],now));
 // All six named bits, preserve non-target fields, and independent side/SNA decoding.
 assert(lightingAmbientBlindZonesPure(true,1,0)==0x10);
 assert(lightingAmbientBlindZonesPure(true,0,2)==0x20);
 assert(lightingAmbientBlindZonesPure(true,2,1)==0x30);
 assert(lightingAmbientBlindZonesPure(true,3,1)==0x20);
 assert(lightingAmbientBlindZonesPure(false,1,1)==0);
 for(uint8_t zones=0;zones<64;++zones){
   uint8_t d[7]={0x0a,17,34,51,80,7,0xfe};
   lightingAmbientSetZonesPure(d,zones);
   assert(lightingAmbientZonesPure(d)==zones&&(d[5]&7)==7&&(d[6]&0xfe)==0xfe);
 }
 // Run the actual production service with a compatible full OEM template.
 // Panel-only mode must not target doors, including during release.
 reset();assert(lightingConfigSave(integrated));
 uint8_t k=0;
 auto scopedTick=[&](uint8_t left,uint8_t right,uint8_t zones=0x3f,uint8_t level=80,uint8_t mode=0x0a){
   now+=295;blindFrame(left,right,k++&15);ambientScopedCar(zones,level,mode);
   now+=5;lightingService();
 };
 // One missing counter can sustain an established same-side warning only.
 {
   auto &obs=lightingAutomation.blind[P4_PARTY];
   blindFrame(1,0,12);blindFrame(1,0,14);
   assert(!lightingBlindFreshPure(obs,now)&&obs.jumps==1);
   blindFrame(1,0,15);blindFrame(1,0,0);
   now+=100;blindFrame(1,0,2);
   assert(lightingBlindWarningPure(obs,now)&&obs.tolerated==1);
   now+=100;blindFrame(1,0,4);
   assert(!lightingBlindFreshPure(obs,now)&&obs.jumps==3);
   blindFrame(1,0,5);blindFrame(1,0,6);blindFrame(0,1,8);
   assert(!lightingBlindWarningPure(obs,now));
   blindFrame(0,1,9);blindFrame(0,1,10);blindFrame(0,0,12);
   assert(!lightingBlindWarningPure(obs,now));
   blindFrame(1,0,13);blindFrame(1,0,14);
   now+=501;blindFrame(1,0,0);
   assert(!lightingBlindWarningPure(obs,now)&&obs.tolerated==1);
 }
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);
 n=sent.size();
 now+=40;ambientScopedCar(0x20);now+=3;lightingService();
 assert(sent.size()==n&&lightingState.ambBlindAppliedZones==0x10);
 assert(lightingState.ambFastIntervals==1&&!lightingState.ambFastRuns);
 now+=40;ambientScopedCar(0x20);now+=3;lightingService();
 assert(sent.size()==n&&!lightingState.ambBlindAppliedZones&&lightingState.ambFastRuns==1);
 now+=100;ambientScopedCar();lightingService();
 assert(lightingNextDelayMs()==2&&sent.size()==n);
 now+=2;lightingService();assert(sent.size()==n+1&&lightingNextDelayMs()==5);
 now+=100;ambientScopedCar();now+=15;lightingService();lightingService();
  assert(lightingState.ambTakeovers==0&&lightingState.ambMissed==1&&sent.size()==n+1);
 now+=100;blindFrame(1,0,k++);ambientScopedCar();now+=5;lightingService();
 assert(sent.size()==n+2);
 // One clear sample must not restore an already lit panel.
 now+=100;blindFrame(0,0,k++);ambientScopedCar(0x20);now+=5;lightingService();
 assert(!lightingState.ambRestores&&lightingState.ambBlindAppliedZones==0x10&&sent.size()==n+2);
 now+=100;blindFrame(1,0,k++);ambientScopedCar(0x20);now+=5;lightingService();
 assert(!lightingState.ambRestores&&sent.size()==n+2);
 now+=50;blindFrame(0,0,k++);now+=150;blindFrame(0,0,k++);now+=150;blindFrame(0,0,k++);ambientScopedCar(0x20);now+=5;lightingService();
 assert(lightingState.ambRestores==1&&!lightingState.ambBlindAppliedZones);
 httpFfLightingStats();
 assert(server.body.find("\"blindFollowMissed\":1")!=std::string::npos&&
        server.body.find("\"ambientScopedRestores\":1")!=std::string::npos);
 scopedTick(1,0);n=sent.size();
 now+=20;ambientScopedCar(0x3f,0,0);now+=5;lightingService();
 assert(sent.size()==n&&!lightingState.ambBlindAppliedZones&&!lightingZoneReadyMask(lightingState.ambZones,now));
 reset();assert(lightingConfigSave(integrated));k=0;
 // A counter discontinuity may preserve only the already-owned warning.
 scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);n=sent.size();
 now+=100;k+=2;blindFrame(1,0,k++);ambientScopedCar();now+=5;lightingService();
 assert(lightingBlindRequestedZones(canTxBarrierState.epoch,now)==0x10);
 assert(sent.size()==n+1&&!lightingState.ambRestores&&lightingState.ambBlindAppliedZones==0x10);
 now+=100;blindFrame(1,0,k++);ambientScopedCar();now+=5;lightingService();
 assert(!lightingState.ambRestores&&lightingState.ambBlindAppliedZones==0x10);
 reset();assert(lightingConfigSave(integrated));k=0;
 // Left clears continuously while right has one transient clear. Restore only left.
 scopedTick(1,1);scopedTick(1,1);scopedTick(1,1);
 now+=50;blindFrame(0,1,k++);now+=150;blindFrame(0,1,k++);now+=150;blindFrame(0,1,k++);ambientScopedCar(1);now+=5;lightingService();
 assert(lightingState.ambRestores==1&&lightingState.ambBlindAppliedZones==0x20);
 now+=100;blindFrame(0,1,k++,P4_PARTY,false);ambientScopedCar(1);now+=5;lightingService();
 assert(lightingState.ambRestores==1&&lightingState.ambBlindAppliedZones==0x20);
 reset();assert(lightingConfigSave(integrated));k=0;
 // A single clear or counter jump cannot release or create a warning.
 // A sustained valid clear needs 3 consecutive samples spanning 300 ms.
 {
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);
   const auto initialRestores=lightingState.ambRestores;
   now+=50;blindFrame(0,0,k++);ambientScopedCar(1);now+=5;lightingService();
   assert(lightingBlindRequestedZones(3,now)==0x10&&lightingState.ambRestores==initialRestores);
   now+=100;blindFrame(0,0,k++);ambientScopedCar(1);now+=5;lightingService();
   assert(lightingState.ambRestores==initialRestores);
   now+=200;blindFrame(0,0,k++);ambientScopedCar(1);now+=5;lightingService();
   assert(lightingState.ambRestores==initialRestores+1&&!lightingState.ambBlindAppliedZones);
   httpFfLightingStats();
   assert(server.body.find("\"blindSideRestores\":[1,0]")!=std::string::npos);
   assert(server.body.find("\"blindRestoreReason\":[1,0]")!=std::string::npos);
 }
 reset();assert(lightingConfigSave(integrated));k=0;
 {
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);
   now+=100;k+=2;blindFrame(1,0,k++);ambientScopedCar();now+=5;lightingService();
   assert(lightingState.ambBlindAppliedZones==0x10&&!lightingState.ambRestores);
   assert(lightingAutomation.blind[P4_PARTY].lastFault==3);
   // No trustworthy warning refresh: the bounded hold eventually releases.
   now+=401;ambientScopedCar(1);now+=5;lightingService();
   assert(!lightingState.ambBlindAppliedZones&&lightingState.ambRestores==1);
   httpFfLightingStats();
   assert(server.body.find("\"blindRestoreReason\":[2,0]")!=std::string::npos);
 }
 reset();auto bothZones=integrated;bothZones.blindScope=BLIND_FRONT_AND_PANELS;
 assert(lightingConfigSave(bothZones));k=0;
 scopedTick(1,0,0x10);scopedTick(1,0,0x10);scopedTick(1,0,0x10);
 assert(lightingState.ambBlindAppliedZones==0x10);
 // An unconfirmed warning must never acquire the newly observed front door.
 now+=100;k+=2;blindFrame(1,0,k++);ambientScopedCar(0x01);now+=5;lightingService();
 assert(lightingState.ambBlindAppliedZones==0x10);
 reset();assert(lightingConfigSave(integrated));k=0;
 // Explicit state machine: use the real test settings (1000/2000 ms).
 // No dependence on ownership; unknown or duplicate input never renews.
 {
   using State=LightingBlindState;using Evidence=LightingBlindEvidence;
   LightingBlindObservation obs{};
   auto frame=[&](uint32_t t,uint8_t l,uint8_t r,uint8_t counter,bool good=true){
     uint8_t d[8]={};d[0]=uint8_t((l<<4)|(r<<6));d[6]=uint8_t(counter<<4);
     d[7]=teslaAdditiveChecksumPure(0x39bu,d);if(!good)d[7]^=1u;
     lightingBlindObservePure(obs,d,8,t,1000,2000);
   };
   auto view=[&](uint8_t side,uint32_t t){return lightingBlindDecisionPure(obs.sides[side],t,2000);};
   frame(100,1,1,0);frame(200,1,1,1);
   assert(view(0,200).state==State::Idle&&view(1,200).state==State::Idle);
   frame(300,1,1,2);
   assert(view(0,300).state==State::Active&&view(1,300).state==State::Active);
   auto noOwner=lightingBlindZoneRequestPure(obs,300,2000,BLIND_FRONT_AND_PANELS,0);
   assert(noOwner.live==0x33&&!noOwner.hold);
   frame(400,0,1,3);frame(700,0,1,4);
   assert(view(0,700).state==State::ClearPending&&view(1,700).state==State::Active);
   frame(800,0,1,4); // duplicate must not refresh either timer
   assert(obs.sides[1].lastWarningMs==700&&obs.sides[0].lastClearMs==700);
   frame(900,0,1,5,false);
   assert(view(0,900).state==State::SignalHold&&view(1,900).state==State::SignalHold);
   auto held=lightingBlindZoneRequestPure(obs,900,2000,BLIND_FRONT_AND_PANELS,0x10);
   assert(!held.live&&held.hold==0x10);
   assert(!lightingBlindZoneRequestPure(obs,900,2000,BLIND_FRONT_AND_PANELS,0).hold);
   frame(1000,1,1,6);frame(1100,1,1,7);
   assert(view(0,1100).state==State::SignalHold&&obs.sides[0].lastWarningMs==300);
   frame(1200,1,1,8);
   assert(view(0,1200).state==State::Active&&obs.sides[0].lastWarningMs==1200);
   frame(1300,0,1,9);frame(1600,0,1,10);frame(1900,0,1,11);frame(2200,0,1,12);
   assert(view(0,2200).state==State::ClearPending);
   frame(2300,0,1,13);
   assert(view(0,2300).state==State::Cleared&&view(0,2300).restoreReason==1);
   assert(view(1,2300).state==State::Active);
   assert(view(1,2800).live&&view(1,2801).state==State::SignalHold);
   assert(view(1,4300).hold&&view(1,4301).state==State::Expired&&view(1,4301).restoreReason==2);
   frame(4400,0,0,14);assert(view(1,4400).state==State::Expired);
   // Unsigned time arithmetic also works across millis() wrap.
   LightingBlindSide wrap{};
   lightingBlindSideStepPure(wrap,Evidence::Warning,0xfffffff0u,1000,2000);
   assert(lightingBlindDecisionPure(wrap,0xfffffff0u+500u,2000).live);
   assert(lightingBlindDecisionPure(wrap,0xfffffff0u+2000u,2000).hold);
   assert(lightingBlindDecisionPure(wrap,0xfffffff0u+2001u,2000).state==State::Expired);
   lightingBlindSideTickPure(wrap,0xfffffff0u+2001u,2000);
   assert(lightingBlindDecisionPure(wrap,0xfffffff0u+20u,2000).state==State::Expired);
   // Stale clear evidence cannot be counted after a gap.
   lightingBlindSideStepPure(wrap,Evidence::Warning,10000,1000,2000);
   lightingBlindSideStepPure(wrap,Evidence::Clear,10100,1000,2000);
   lightingBlindSideStepPure(wrap,Evidence::Clear,10400,1000,2000);
   lightingBlindSideStepPure(wrap,Evidence::Clear,11200,1000,2000);
   assert(wrap.state==State::ClearPending&&wrap.clearCount==1&&wrap.clearSince==11200);
 }
 // Solar position selects only the blind brightness, never the warning itself.
 {
   LightingSolarObservation sample;
   uint8_t solar[8]={0,0,0,0xfb}; // bits 2:1 = 01; surrounding bits set
   lightingSolarObservePure(sample,solar,8,0xfffffff0u);
   assert(lightingSolarKnownPure(sample,0xfffffff0u+LIGHTING_SOLAR_MAX_AGE_MS));
   assert(!lightingSolarKnownPure(sample,0xfffffff0u+LIGHTING_SOLAR_MAX_AGE_MS+1));
   LightingConfig levels=integrated;levels.blindDay=30;levels.blindNight=90;
   assert(lightingConfigSave(levels));
   auto observeSun=[&](uint8_t bus,uint8_t value,uint8_t length=8){
     solar[3]=value;lightingObserve(bus,0x2d3,length,solar,canTxBarrierState.epoch,now);
   };
   observeSun(P4_PARTY,0);observeSun(P4_BODY,0);
   assert(!lightingAmbientBlindSnapshot(now).dayKnown&&!lightingAutomation.solar.frames);
   observeSun(P4_CHASSIS,0xfb);
   assert(lightingAmbientBlindSnapshot(now).daytime&&sent.empty());
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);
   assert(!sent.empty()&&sent.back().data[4]==30);
   observeSun(P4_CHASSIS,0xf9);
   scopedTick(1,0);assert(sent.back().data[4]==90);
   httpFfLightingStats();
   assert(server.body.find("\"blindDayKnown\":true")!=std::string::npos&&
          server.body.find("\"blindDaytime\":false")!=std::string::npos&&
          server.body.find("\"blindSelectedLevel\":90")!=std::string::npos);
   observeSun(P4_CHASSIS,4);
   scopedTick(1,0);assert(!lightingAmbientBlindSnapshot(now).dayKnown&&sent.back().data[4]==30);
   observeSun(P4_CHASSIS,6);assert(!lightingAmbientBlindSnapshot(now).dayKnown);
   observeSun(P4_CHASSIS,0,7);assert(!lightingAmbientBlindSnapshot(now).dayKnown);
   observeSun(P4_CHASSIS,2);
   const uint32_t observed=now;
   now+=100;assert(lightingConfigSave(levels));
   assert(lightingAmbientBlindSnapshot(now).daytime&&lightingAutomation.solar.ms==observed);
   now=observed+LIGHTING_SOLAR_MAX_AGE_MS+1;
   lightingService();assert(!lightingAmbientBlindSnapshot(now).dayKnown);
   httpFfLightingStats();assert(server.body.find("\"blindDaytime\":null")!=std::string::npos);
   observeSun(P4_CHASSIS,2);assert(lightingAmbientBlindSnapshot(now).daytime);
   ++canTxBarrierState.epoch;lightingService();assert(!lightingAmbientBlindSnapshot(now).dayKnown);
   reset();assert(lightingConfigSave(integrated));k=0;
 }
 auto scopedExpect=[&](uint8_t zones,bool restore,uint8_t owned){
   assert(!sent.empty()&&sent.back().can_id==0x679);
   auto &f=sent.back();
   assert(lightingAmbientZonesPure(f.data)==zones&&!(zones&0x0f));
   assert((f.data[5]&7)==6&&(f.data[6]&0xfe)==0xa0);
   assert(f.data[1]==(restore?17:255)&&f.data[2]==(restore?34:0)&&f.data[3]==(restore?51:0));
   assert(f.data[4]==(restore?80:60));
   assert(lightingState.ambBlindAppliedZones==owned);
 };
 scopedTick(1,0);scopedTick(1,0);assert(sent.empty());
 scopedTick(1,0);scopedExpect(0x10,false,0x10);
 assert(sent.back().data[5]==0x86&&sent.back().data[6]==0xa0);
 scopedTick(1,2);scopedExpect(0x30,false,0x30);
 assert(sent.back().data[5]==0x86&&sent.back().data[6]==0xa1);
  // The ended left side is restored while the right side remains owned.
  now+=50;blindFrame(0,2,k++);now+=150;blindFrame(0,2,k++);
  scopedTick(0,2);scopedExpect(0x10,true,0x20);
 // A failed release retains only the right panel until retry succeeds.
  now+=50;blindFrame(0,0,k++);now+=150;blindFrame(0,0,k++);
  txSuccess=false;scopedTick(0,0,0x01);scopedExpect(0x20,true,0x20);
  txSuccess=true;scopedTick(0,0,0x01);scopedExpect(0x20,true,0);
 // Door-only templates cannot arm either panel. Panel-only templates suffice.
 n=sent.size();scopedTick(1,0,0x3f,80,0x08);assert(sent.size()==n);
 scopedTick(1,0,0x3f,127);assert(sent.size()==n);
 scopedTick(1,0,0x03);assert(sent.size()==n);
 scopedTick(1,0,0x10,5);scopedExpect(0x10,false,0x10);
 auto disabled=integrated;disabled.blind=0;assert(lightingConfigSave(disabled));
 now+=295;ambientScopedCar(0x02);now+=5;lightingService();
 assert(lightingAmbientZonesPure(sent.back().data)==0x10&&sent.back().data[4]==5&&!lightingState.ambBlindAppliedZones);
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(0,1,0x20);scopedTick(0,1,0x20);scopedTick(0,1,0x20);scopedExpect(0x20,false,0x20);
 writeOk=false;assert(!lightingConfigSave(disabled));writeOk=true;
 assert(!lightingConfigOk);
 txSuccess=false;scopedTick(0,1,0x10);scopedExpect(0x20,true,0x20);
 txSuccess=true;scopedTick(0,1,0x10);scopedExpect(0x20,true,0);
 n=sent.size();scopedTick(0,1,0x20);assert(sent.size()==n);
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(0,1,0x20);scopedTick(0,1,0x20);scopedTick(0,1,0x20);scopedExpect(0x20,false,0x20);
 for(const auto &frame:sent)if(frame.can_id==0x679)assert(!(lightingAmbientZonesPure(frame.data)&0x0f));
 // Only a transient queue timeout can retry. Re-evaluate the live warning
 // and OEM window, and commit ownership only after successful enqueue.
 enum RetryCase { Recover, QueueStillFull, WarningCleared, WindowExpired, PermanentError };
 for(auto scenario:{Recover,QueueStillFull,WarningCleared,WindowExpired,PermanentError}){
   reset();assert(lightingConfigSave(integrated));k=0;
   scopedTick(1,0);scopedTick(1,0);
   ambientError=scenario==PermanentError?-1:ESP_ERR_TIMEOUT;
   scopedTick(1,0);
   assert(sent.size()==1&&!lightingState.ambApplied&&!lightingState.ambLastValid);
   assert(!lightingState.ambPreparedValid);
   if(scenario==WarningCleared)blindFrame(0,0,k++);
   if(scenario!=QueueStillFull)ambientError=ESP_OK;
   now+=scenario==WindowExpired?10:5;
   lightingService();
   const bool retried=scenario==Recover||scenario==QueueStillFull;
   assert(sent.size()==(retried?2u:1u));
   if(scenario==Recover){
     scopedExpect(0x10,false,0x10);
     assert(lightingState.ambLastMs==now);
   }else assert(!lightingState.ambLastValid&&!lightingState.ambApplied);
   ambientError=ESP_OK;
   now+=2;lightingService();
   assert(sent.size()==(retried?2u:1u));
   scopedTick(1,0);scopedExpect(0x10,false,0x10);
 }
 // While both panels are being enqueued, OEM refreshes only the right.
 // Retain the left warning and use the new right baseline on later release.
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(1,1);scopedTick(1,1);
 onAmbientSend=[](){ambientScopedCar(0x20,35);};
 scopedTick(1,1);
 onAmbientSend=nullptr;
 assert(lightingState.ambBlindAppliedZones==0x10);
 assert(lightingZoneReadyMask(lightingState.ambZones,now)==0x3f);
 assert(lightingBlindRequestedZones(canTxBarrierState.epoch,now)==0x30);
 scopedTick(1,1,0x01);scopedExpect(0x20,false,0x30);
 now+=50;blindFrame(1,0,k++);now+=150;blindFrame(1,0,k++);scopedTick(1,0,0x01);
 assert(lightingAmbientZonesPure(sent.back().data)==0x20&&sent.back().data[4]==35);
 // OEM stops streaming: no free-run, ownership expires in bounded time.
 reset();assert(lightingConfigSave(integrated));k=0;
 scopedTick(0,1);scopedTick(0,1);scopedTick(0,1);scopedExpect(0x20,false,0x20);
 n=sent.size();now+=1600;lightingService();assert(sent.size()==n&&!lightingState.ambBlindAppliedZones);
 // Runtime capability loss and missing explicit opt-in never produce a warning write.
 for(int blocked=0;blocked<3;++blocked){
   reset();auto cfg=integrated;cfg.blind=blocked!=0;assert(lightingConfigSave(cfg));k=0;
   if(blocked==1)bodyProfileSupported=false;if(blocked==2)vehicleProfileSetupMode=true;
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);assert(sent.empty());
 }
 // A verified warning intent survives ordinary OEM updates. An exact native
 // match needs no redundant TX, but does not claim or restore module ownership.
 {
   reset();assert(lightingConfigSave(integrated));k=0;
   const uint8_t bit=0x10;
   for(int i=0;i<3;++i){
     now+=295;blindFrame(1,0,k++&15);
     auto effect=lightingAmbientEffect(lightingState,LightingAmbientOwner::Blind,now,true,bit);
     uint8_t frame[7]={0x0a,effect.r,effect.g,effect.b,effect.level,6,0xa0};
     lightingAmbientSetZonesPure(frame,bit);
     lightingObserve(P4_BODY,0x679,7,frame,3,now);
     now+=5;lightingService();
   }
   assert(sent.empty()&&lightingBlindRequestedZones(3,now)==bit);
   assert(lightingBlindOemMatchingZones(lightingState,now)==bit&&!lightingState.ambBlindAppliedZones);
   assert(!lightingState.ambBlindPending);
   httpFfLightingStats();
   assert(server.body.find("\"blindIntentZones\":16")!=std::string::npos);
   assert(server.body.find("\"blindWarningState\":[1,0]")!=std::string::npos&&
          server.body.find("\"blindSideState\":[0,0]")!=std::string::npos);
   assert(server.body.find("\"blindOemMatchingZones\":16")!=std::string::npos);
   now+=295;blindFrame(0,0,k++&15);ambientScopedCar(bit);now+=5;lightingService();
   assert(sent.empty()&&!lightingBlindRequestedZones(3,now)&&!lightingBlindOemMatchingZones(lightingState,now));
 }
 // Independent scoped effect arbitration and exact per-zone baseline colors.
 LightingAmbientZoneEngine zones{};
 uint8_t leftBase[7]={0x0a,17,34,51,35,6,0xa0},rightBase[7]={0x0a,80,90,100,70,6,0xa0};
 lightingAmbientSetZonesPure(leftBase,0x11);lightingAmbientSetZonesPure(rightBase,0x22);
 lightingZoneObserve(zones,leftBase,100);lightingZoneObserve(zones,rightBase,200);
 LightingAmbientIntent layers[2]={{LightingAmbientOwner::Blind,0x11,255,0,0,60,false},
    {LightingAmbientOwner::Turn,0x33,0,255,0,70,false}};
 // A combined door + panel warning wins over the overlapping turn.
 auto plan=lightingZonePlan(zones,layers,205);assert(plan.zones==0x11&&plan.owner==LightingAmbientOwner::Blind&&plan.frame[4]==60);
 layers[1].zones=0x22;
 assert(lightingZoneAccept(zones,plan));
 plan=lightingZonePlan(zones,layers,210);assert(plan.zones==0x22&&plan.owner==LightingAmbientOwner::Turn);
 assert(lightingZoneAccept(zones,plan));
 layers[0]={};layers[1]={};plan=lightingZonePlan(zones,layers,230);
 auto checkRestore=[&](const LightingAmbientZonePlan &p){
   assert(p.owner==LightingAmbientOwner::None);
   assert((p.zones==0x11&&p.frame[1]==17&&p.frame[4]==35)||(p.zones==0x22&&p.frame[1]==80&&p.frame[4]==70));
 };
 checkRestore(plan);uint8_t firstRestore=plan.zones;assert(lightingZoneAccept(zones,plan));
 plan=lightingZonePlan(zones,layers,240);checkRestore(plan);assert(plan.zones!=firstRestore);
 // Race: newer OEM observation must invalidate this prepared plan.
 lightingZoneObserve(zones,plan.zones==0x11?leftBase:rightBase,241);assert(!lightingZoneAccept(zones,plan));
 {
   LightingAmbientZoneEngine e{};
   LightingAmbientIntent desired[2]={{LightingAmbientOwner::Blind,0x10,255,0,0,60,false},{}};
   uint8_t base[7]={0x0a,10,20,30,35,6,0xa0};
   lightingAmbientSetZonesPure(base,0x10);
   lightingZoneObserve(e,base,10);
   auto requested=lightingZonePlan(e,desired,15);
   assert(requested.zones==0x10&&lightingZoneAccept(e,requested));
   lightingZoneObserve(e,requested.frame,100);
   assert(lightingZoneOwnerMask(e,LightingAmbientOwner::Blind)==0x10);
   assert(!lightingZoneOemMatchingMask(e,desired[0],100));
   assert(!lightingZonePlan(e,desired,105).zones);
   assert(!memcmp(e.zone[4].frame,requested.frame,7));
   // Different genuine color refresh updates the original baseline without
   // claiming that OEM matches. OFF/SNA and stale baselines cannot match.
   lightingZoneObserve(e,base,200);
   assert(!lightingZoneOemMatchingMask(e,desired[0],200));
   assert(!lightingZoneOemMatchingMask(e,desired[0],1801));
   uint8_t off[7]={};lightingZoneObserve(e,off,201);
   assert(!lightingZoneOemMatchingMask(e,desired[0],201));
 }
  // Independent sides: each valid OEM refresh changes only its own restore
  // template. An ended side must be restored despite continuous updates on
  // the still-active side, then that side can be reapplied in the next slot.
  {
    LightingAmbientZoneEngine e{};
    uint8_t left[7]={0x0a,11,22,33,25,6,0xa0};
    uint8_t right[7]={0x0a,44,55,66,45,6,0xa0};
    lightingAmbientSetZonesPure(left,0x10);lightingAmbientSetZonesPure(right,0x20);
    lightingZoneObserve(e,left,100);lightingZoneObserve(e,right,101);
    LightingAmbientIntent desired[2]={{LightingAmbientOwner::Blind,0x30,255,0,0,60,false},{}};
    auto p=lightingZonePlan(e,desired,102);assert(p.zones==0x30&&lightingZoneAccept(e,p));
    left[1]=71;left[4]=31;right[1]=81;right[4]=51;
    lightingZoneObserve(e,left,200);lightingZoneObserve(e,right,201);
    assert(lightingZoneOwnerMask(e,LightingAmbientOwner::Blind)==0x30);
    assert(e.zone[4].frame[1]==71&&e.zone[5].frame[1]==81);
    desired[0].zones=0x20;
    p=lightingZonePlan(e,desired,202);
    assert(p.owner==LightingAmbientOwner::None&&p.zones==0x10&&p.frame[1]==71&&p.frame[4]==31);
    // A failed enqueue never commits the plan; the next refresh still yields
    // the same restore, including an updated template.
    left[1]=72;lightingZoneObserve(e,left,203);lightingZoneObserve(e,right,204);
    p=lightingZonePlan(e,desired,205);
    assert(p.zones==0x10&&p.frame[1]==72&&lightingZoneAccept(e,p));
    lightingZoneObserve(e,right,206);
    p=lightingZonePlan(e,desired,207);
    assert(p.owner==LightingAmbientOwner::Blind&&p.zones==0x20&&lightingZoneAccept(e,p));
    desired[0]={};p=lightingZonePlan(e,desired,208);
    assert(p.owner==LightingAmbientOwner::None&&p.zones==0x20&&p.frame[1]==81&&p.frame[4]==51);
    uint8_t off[7]={};lightingZoneObserve(e,off,209);
    assert(!lightingZoneOwnerMask(e,LightingAmbientOwner::Blind)&&!lightingZoneReadyMask(e,209));
  }
 // Night, panels + front doors. No active restore on one clear, even
 // when a full OEM frame arrives. Reapply only on verified warning.
 reset();LightingConfig night;night.blind=1;night.blindScope=BLIND_FRONT_AND_PANELS;
 assert(lightingConfigSave(night));k=0;
 uint8_t dark[8]={};lightingObserve(P4_CHASSIS,0x2d3,8,dark,canTxBarrierState.epoch,now);
 scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);n=sent.size();
 assert(lightingState.ambBlindAppliedZones==0x11&&sent.back().data[4]==60);
 now+=100;blindFrame(0,0,k++);ambientScopedCar();now+=5;lightingService();
 assert(sent.size()==n+1&&!lightingState.ambRestores&&lightingState.ambBlindAppliedZones==0x11);
 now+=100;blindFrame(2,0,k++);ambientScopedCar();now+=5;lightingService();
 assert(sent.size()==n+2&&lightingAmbientZonesPure(sent.back().data)==0x11&&sent.back().data[4]==60);
 now+=100;blindFrame(3,0,k++);ambientScopedCar(0x20);now+=5;lightingService();
 assert(!lightingState.ambRestores&&lightingState.ambBlindAppliedZones==0x11);
 // All scopes on the actual runtime, with release against a disjoint OEM update.
 const uint8_t leftMasks[]={0x10,0x01,0x11,0x15};
 for(uint8_t scope=0;scope<4;scope++){
   reset();LightingConfig cfg;assert(cfg.blindScope==2&&!cfg.blind&&cfg.blindNight==60);
   cfg.blindClearTicks=3;cfg.blindHoldTicks=5;cfg.blind=1;cfg.blindScope=scope;assert(lightingConfigSave(cfg));k=0;
   const uint8_t left=leftMasks[scope],right=left<<1;
   scopedTick(1,0);scopedTick(1,0);scopedTick(1,0);
   assert(lightingAmbientZonesPure(sent.back().data)==left&&sent.back().data[4]==60);
   scopedTick(0,2);assert(lightingAmbientZonesPure(sent.back().data)==(left|right));
   scopedTick(1,2);assert(lightingAmbientZonesPure(sent.back().data)==(left|right));
   now+=50;blindFrame(0,0,k++);now+=150;blindFrame(0,0,k++);
   scopedTick(0,0,right);assert(lightingAmbientZonesPure(sent.back().data)==(left|right)&&sent.back().data[4]==80);
   assert(!lightingState.ambBlindAppliedZones);
 }
 reset();LightingConfig partial;partial.blind=1;assert(lightingConfigSave(partial));k=0;
 scopedTick(1,0,0x10);scopedTick(1,0,0x10);scopedTick(1,0,0x10);
 assert(lightingState.ambBlindAppliedZones==0x10);
 scopedTick(1,0,1);assert(lightingState.ambBlindAppliedZones==0x11);
 // A turn effect can use only the opposite side during a blind warning.
 {
   reset();auto all=integrated;all.ambient=1;assert(lightingConfigSave(all));k=0;
   apSample(1);scopedTick(0,0);scopedTick(0,0);
   apSample(3);lightingService();scopedTick(0,0);
   assert(!lightingState.ambApplied);
   scopedTick(1,0);assert(lightingState.ambBlindAppliedZones==0x10);
   scopedTick(1,0,0x22);assert(lightingState.ambBlindAppliedZones==0x10);
   // lower-priority effect gets only other zones; original left warning not refreshed.
   now+=50;uint8_t turnData[7]={0x10};lightingObserve(P4_BODY,0x3e3,7,turnData,canTxBarrierState.epoch,now);
   lightingObserve(P4_BODY,0x3e2,7,turnData,canTxBarrierState.epoch,now);
   assert(lightingScopedTurnZones(lightingState,now,0x11)==0x2a);
   assert(lightingScopedTurnZones(lightingState,now,0x22)==0x15);
   assert(!lightingScopedTurnZones(lightingState,now,0x33));
   scopedTick(1,0,0x22);
   assert(lightingState.ambBlindAppliedZones==0x10);
   assert(lightingZoneOwnerMask(lightingState.ambZones,LightingAmbientOwner::Turn)!=0);
   assert(lightingAmbientZonesPure(sent.back().data)==0x2a);
   n=sent.size();now+=20;ambientScopedCar();now+=5;lightingService();
   assert(sent.size()==n&&lightingState.ambBlindAppliedZones==0x10);
 }
 // Check the actual default and shortest window using 20 ms speed samples.
 assert(integrated.reservedFogMinKph==10&&integrated.fogDecelX10==20&&integrated.fogWindow==2);
 for(int ticks:{1,2})for(int scenario:{0,1,2}){
   reset();auto cfg=integrated;cfg.fogWindow=ticks;assert(lightingConfigSave(cfg));
   const int start=scenario==1?992:1000;
   const int drop=72*ticks-(scenario==2?8:0);
   for(int i=0;i<=5*ticks;++i){
     now=100+20*i;fresh();fogTemplate();speedFrame(start-drop*i/(5*ticks),i);accelFrame(scenario==2?-199:-200,i);lightingService();
     if(i<5*ticks)assert(sent.empty());
   }
   assert(lightingAutomation.decel.hasRate);
   assert(lightingAutomation.decel.events==(scenario!=2?1u:0u));
   assert(sent.size()==(scenario!=2?1u:0u));
 }
 // Preserve previous explicit settings in the longer-window regression suite.
 integrated.reservedFogMinKph=40;integrated.fogDecelX10=50;integrated.fogWindow=5;
 reset();assert(lightingConfigSave(integrated));lightingSettingsLoad();
 assert(lightingAmbientConfig.reservedFogMinKph==40&&lightingAmbientConfig.fogDecelX10==50&&lightingAmbientConfig.fogWindow==5);
 // A configured start speed of 30 km/h remains valid.
 assert(integrated.fogAutoCount==5);
 for(int speed:{3000,2900}){
   reset();auto low=integrated;low.reservedFogMinKph=30;assert(lightingConfigSave(low));gear118Raw=4;
   for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();fogMotion(speed-200*i,i,-500);lightingService();}
   assert(lightingAutomation.decel.events==1u);
   assert(lightingState.strobe.fogEdges==9u);
 }
 integrated.fogAutoCount=30;
 // Detection stays independent of brake/accelerator. -5.00 m/s^2 over
 // 500 ms qualifies. Only one trigger, even if the service is called repeatedly.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;apSample(1);
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingAutomation.decel.events==1&&lightingAutomation.decel.decelX10>=50);
 assert(lightingState.strobe.fogAutomatic);
 assert(sent.size()==1&&sent.back().can_id==0x273);
 n=sent.size();lightingService();assert(sent.size()==n);
 // Sustained speed and fresh template: complete exactly 30 cycles, no
 // new light-on edge after quota exhaustion; no replay from the same detection.
 for(int i=6;i<=65;i++){
   now=100+100*i;fresh();fogTemplate();fogMotion(5000,i);lightingService();
 }
 assert(lightingAutomation.decel.events==1&&!lightingState.strobe.fogAutomatic);
 n=sent.size();now+=100;fresh();fogTemplate();speedFrame(5000,66);lightingService();assert(sent.size()==n);
 // Real separated deceleration episodes stack, retain phase and continue
 // past the old six-second deadline. At most 30 outstanding complete cycles.
 reset();auto stackCfg=integrated;stackCfg.fogCooldown=1;assert(lightingConfigSave(stackCfg));gear118Raw=4;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingState.strobe.fogEdges==59);
 bool stacked=false;
 for(int i=6;i<=23;++i){
   now=100+100*i;fresh();fogTemplate();fogMotion(i<=18?5000:5000-200*(i-18),i,i<18?0:-500,i==18);
   const auto oldEdges=lightingState.strobe.fogEdges;
   lightingService();
   if(lightingAutomation.decel.events==2&&!stacked){
     assert(lightingState.strobe.fogEdges>oldEdges);stacked=true;
   }
 }
 assert(stacked&&lightingAutomation.decel.events==2);
 for(int i=24;i<=65;++i){now=100+100*i;fresh();fogTemplate();fogMotion(4000,i);lightingService();}
 assert(lightingState.strobe.fogAutomatic&&lightingState.strobe.fogEdges>0);
 for(int i=66;i<=125;++i){now=100+100*i;fresh();fogTemplate();fogMotion(4000,i);lightingService();}
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges&&sent.size()==78);
 for(size_t i=0;i<sent.size();++i)assert(bool(sent[i].data[2]&0x80u)==(i%2==0));
 // Saturation preserves half-cycle parity; additions never reset cadence or watchdog.
 reset();assert(lightingConfigSave(stackCfg));fogTemplate();auto &quota=lightingState.strobe;
 for(int i=0;i<8;i++)lightingStrobeStartAutoFog(quota,now,5);
 assert(quota.fogEdges==60&&!quota.fogOn);
 quota.fogEdges=59;quota.fogOn=true;quota.fogAttempted=true;quota.fogAttemptMs=now;auto progress=quota.fogProgressMs;
 lightingStrobeStartAutoFog(quota,now,30);lightingStrobeStartAutoFog(quota,now,30);
 assert(quota.fogEdges==59&&quota.fogOn&&quota.fogAttempted&&quota.fogProgressMs==progress);
 // Stalled sends cannot spin forever, even when fresh OEM data continues.
 reset();assert(lightingConfigSave(stackCfg));gear118Raw=4;txSuccess=false;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingState.strobe.fogEdges==60);
 for(int i=6;i<=56;++i){now=100+100*i;fresh();fogTemplate();fogMotion(5000,i);lightingService();}
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);txSuccess=true;
 // Speed gaps and duplicate speed samples do not change acceleration triggering.
 for(int mode=0;mode<5;++mode){
   reset();auto cfg=integrated;cfg.fogDecelX10=40;cfg.fogAutoCount=5;
   assert(lightingConfigSave(cfg));gear118Raw=4;testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;
   for(int i=0;i<=25;++i){
     now=100+20*i;
     if((mode==0||mode==2||mode==3||mode==4)&&i==10){accelFrame(-400,i);continue;}
     if((mode==2&&i==11)||(mode==3&&i==20)){accelFrame(-400,i);continue;}
     now=100+20*i;fresh();fogTemplate();
     speedFrame(6000-(mode==4?16:32)*i,i+6+(mode==1&&i>10));
     if(mode==1&&i==10){
       speedFrame(6000-32*i-8,i+7);
     }
     accelFrame(mode==4?-399:-400,i);lightingService();
     if(i<25)assert(sent.empty());
   }
   const auto &d=lightingAutomation.decel;
   assert(d.events==(mode<4?1u:0u));
   assert(sent.size()==(mode<4?1u:0u));
   assert(d.hasRate&&!d.rejected);
 }
 // No PARTY speed samples, invalid speed, negative speed, and changing speed
 // must all produce the same event when D-gear acceleration is valid.
 for(int speedCase=0;speedCase<4;++speedCase){
   reset();auto cfg=integrated;cfg.fogAuto=1;cfg.fogDecelX10=20;cfg.fogWindow=2;
   assert(lightingConfigSave(cfg));gear118Raw=4;
   for(int i=0;i<=30;++i){
     now=100+10*i;fresh();fogTemplate();
     if(speedCase==1)speedFrame(0,i);
     if(speedCase==2)speedFrame(-80,i);
     if(speedCase==3)speedFrame(6000,i,P4_PARTY,false);
     accelFrame(-200,i);lightingService();
   }
   assert(lightingAutomation.decel.events==1&&lightingState.strobe.fogAutomatic);
 }
 // Once active, speed loss, invalid frames and unavailable global speed do
 // not stop output while fresh D-gear acceleration and templates continue.
 reset();auto noSpeed=integrated;noSpeed.fogAuto=1;noSpeed.fogDecelX10=20;noSpeed.fogWindow=2;
 assert(lightingConfigSave(noSpeed));gear118Raw=4;nagCtx.vehicleSpeedValid=false;
 for(int i=0;i<=80;++i){
   now=100+10*i;fresh();fogTemplate();
   if(i==25)speedFrame(6000,i,P4_PARTY,false);
   accelFrame(-300,i);lightingService();
 }
 assert(lightingAutomation.decel.events==1&&lightingAutomation.decel.diag.abnormal()==0);
 assert(lightingState.strobe.fogAutomatic&&sent.size()>1);
 // Invalid acceleration must still break confirmation.
 for(int fault=0;fault<3;++fault){
   reset();assert(lightingConfigSave(integrated));gear118Raw=4;
   for(int i=0;i<=25;++i){now=100+10*i;fresh();fogTemplate();
     if(i==15)accelFrame(fault==0?-2048:-500,i,P4_CHASSIS,4,fault!=1,fault==2?7:8);
     else accelFrame(-500,i);
     lightingService();
   }
   assert(!lightingAutomation.decel.events&&sent.empty());
 }
 // Even with a sequential counter, a time gap breaks confirmation.
 reset();assert(lightingConfigSave(integrated));
 for(int i=0;i<=50;i++){
   now=100+10*i+(i>=25?50:0);
   if(i%2==0)speedFrame(6000,i/2);
   accelFrame(-500,i);
 }
 assert(!lightingAutomation.decel.events&&lightingAutomation.decel.rejected==1);
 // A second event inside cooldown is consumed, never replayed at expiry.
 reset();assert(lightingConfigSave(integrated));
 for(int i=0;i<=1200;i++){
   now=100+10*i;if(i%2==0)speedFrame(6000,i/2);
   accelFrame(i>50&&i<110?0:-500,i);
   if(i==109)assert(!lightingAutomation.decel.latched);
 }
 assert(lightingAutomation.decel.events==1&&lightingAutomation.decel.latched);
 // Constant speed samples cannot mask genuine direct acceleration, even at wrap.
 reset();assert(lightingConfigSave(integrated));
 for(int i=0;i<=50;i++){
   now=uint32_t(-250+10*i);if(i%2==0)speedFrame(6000,i/2);accelFrame(-500,i);
 }
 assert(lightingAutomation.decel.events==1&&lightingDecelConsume(lightingAutomation.decel,now));
 now+=51;speedFrame(6000,26);assert(!lightingDecelFresh(lightingAutomation.decel,now));
 // In either build, automatic strobe never overrides a genuine
 // OEM ON; missed/rejected events are not queued for later replay.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogOemOn();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingAutomation.decel.events==1&&!lightingState.strobe.fogAutomatic&&sent.empty());
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());
 // Cancel automatic actuation on stale acceleration; release only a previously
 // owned light using a fresh template, and never continue after recovery.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
 now+=250;fresh();fogTemplate();lightingService();
 assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);
 assert(sent.size()==2&&!(sent.back().data[2]&0x80u));
 n=sent.size();canTxBarrierState.epoch++;lightingService();assert(sent.size()==n);
 // Successful disable, stale acceleration and active OEM takeover stop the
 // automatic owner; no synthetic OFF against a genuine OEM ON.
 for(int cancel=0;cancel<5;++cancel){
   reset();assert(lightingConfigSave(integrated));gear118Raw=4;
   for(int i=0;i<=5;++i){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
   assert(sent.size()==1&&lightingState.strobe.fogAutomatic);
   now+=100;fresh();
   if(cancel==0){auto cfg=integrated;cfg.fogAuto=0;assert(lightingConfigSave(cfg));fogTemplate();}
   else if(cancel==1){fogTemplate();speedFrame(4800,6,P4_PARTY,false);}
   else if(cancel==2){fogOemOn();speedFrame(4800,6);}
   else{fogTemplate();speedFrame(4800,6);if(cancel==3)accelFrame(-2048,51);}
   lightingService();assert(!lightingState.strobe.fogAutomatic&&!lightingState.strobe.fogEdges);
   if(cancel==2)assert(sent.size()==1);else assert(sent.size()==2&&!(sent.back().data[2]&0x80u));
 }
 // No template at trigger time: consume event, do not replay later.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;
 for(int i=0;i<=5;++i){now=100+100*i;fresh();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingAutomation.decel.events==1&&sent.empty());
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());
 // Default OFF, unsupported profile and profile setup prohibit automatic output.
 for(int blocked=0;blocked<3;++blocked){
   reset();auto cfg=integrated;cfg.fogAuto=blocked!=0;assert(lightingConfigSave(cfg));gear118Raw=4;
   if(blocked==1)bodyProfileSupported=false;if(blocked==2)vehicleProfileSetupMode=true;
   for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
   assert(sent.empty()&&!lightingState.strobe.fogAutomatic);
 }
 // Passive diagnostics are read-only even with bench output compiled in.
 reset();assert(lightingConfigSave(integrated));gear118Raw=4;passive=true;
 for(int i=0;i<=5;i++){now=100+100*i;fresh();fogTemplate();fogMotion(6000-200*i,i,-500);lightingService();}
 assert(lightingAutomation.decel.events==1&&sent.empty());passive=false;
 now+=100;fresh();fogTemplate();speedFrame(4800,6);lightingService();assert(sent.empty());

 // AP permission, genuine push, feedback, failed TX, four successful frames and exit.
 auto longBeamButton=[&](bool withBody){
   button(false);button(true);
   for(int i=0;i<20;++i){
     now+=100;fresh();button(true);if(withBody)body();lightingService();
   }
   assert(lightingState.beam.running);
 };
 // Button gesture needs a deliberate released-to-pressed edge and continuous
 // fresh samples for two seconds. A later tap cancels, and stale input or AP
 // exit cannot restart a held key.
 {
   ApBeam reordered{};
   reordered.buttonInput(true,false,100);reordered.buttonInput(true,true,101);
   for(uint32_t t=201;t<=2101;t+=100){
     reordered.buttonInput(true,true,t);
     reordered.buttonTick(true,t-1); // service clock sampled before RX
     assert(reordered.buttonPending&&!reordered.running);
   }
   assert(reordered.buttonClockSkips==20&&!reordered.buttonGapRejects);
   reordered.buttonTick(true,2101);assert(reordered.running&&reordered.buttonGestureResult==5);
   reordered.buttonInput(true,false,2201);reordered.buttonInput(true,true,2301);
   assert(!reordered.running&&reordered.buttonGestureResult==6);
   ApBeam b{};
   b.buttonInput(true,true,100);b.buttonTick(true,2200);assert(!b.running);
   b.buttonInput(true,false,2201);b.buttonInput(true,true,2202);
   for(uint32_t t=2302;t<4202;t+=100){b.buttonInput(true,true,t);b.buttonTick(true,t);assert(!b.running);}
   b.buttonInput(true,true,4202);b.buttonTick(true,4202);assert(b.running);
   b.buttonInput(true,true,4252);assert(b.running);
   b.buttonInput(true,false,4302);b.buttonInput(true,true,4402);assert(!b.running);
   b.buttonInput(true,false,4502);b.buttonInput(true,true,4602);b.buttonTick(true,4853);assert(b.buttonGapRejects==1&&b.buttonGestureResult==2);
   b.buttonInput(true,true,6700);b.buttonTick(true,6700);assert(!b.running);
   b.buttonInput(false,true,6800);b.buttonInput(true,true,6900);b.buttonTick(true,9000);assert(!b.running);
   b.buttonInput(true,false,9100);b.buttonInput(true,true,9200);
   b.buttonInput(true,true,11200);b.buttonTick(true,11200);assert(!b.running);
 }
 {
   reset();testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;apSample(3);
   LightingConfig cfg;cfg.apBeam=1;cfg.high=1;cfg.highTrig=1;assert(lightingConfigSave(cfg));
   button(false);button(true);assert(!lightingState.strobe.high.armed&&!lightingState.beam.running);
   for(int i=0;i<19;++i){now+=100;fresh();button(true);lightingService();assert(!lightingState.beam.running&&!lightingState.strobe.high.armed);}
   now+=100;fresh();button(true);lightingService();assert(lightingState.beam.running&&!lightingState.strobe.high.armed);
   httpFfLightingStats();
   assert(server.body.find("\"apBeamButtonRawSeen\":5")!=std::string::npos&&
          server.body.find("\"apBeamButtonGestureResult\":5")!=std::string::npos&&
          server.body.find("\"apBeamApActive\":true")!=std::string::npos);

   now+=100;button(false);now+=100;button(true);lightingService();assert(!lightingState.beam.running);
 }
 {
   reset();testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;apSample(3);
   LightingConfig cfg;cfg.apBeam=1;assert(lightingConfigSave(cfg));
   button(false);button(true);
   now+=1000;fresh();lightingService();assert(!lightingState.beam.running);
   now+=1000;fresh();button(true);lightingService();assert(!lightingState.beam.running);
   // A real release is needed after the interrupted hold.
   button(false);button(true);
   for(int i=0;i<10;++i){now+=100;fresh();button(true);lightingService();}
   apSample(1);lightingService();assert(!lightingState.beam.running);
   apSample(3);
   for(int i=0;i<25;++i){now+=100;fresh();button(true);lightingService();}
   assert(!lightingState.beam.running);
 }
 reset();apSample(3);server.args={{"apForcedHighBeam","1"}};httpFfLightingUpdate();
 assert(server.status==200);lightingSettingsLoad();assert(lightingAmbientConfig.apBeam);
 uint8_t apLamp[8]={};
 auto report=[&](int level){apLamp[0]=level<<4;lightingObserve(P4_BODY,0x3f6,8,apLamp,3,now);};
 rawStalk(0,13);rawStalk(2,14);rawStalk(0,15);report(0);lightingService();
 assert(lightingState.beam.running&&sent.empty());
 now+=119;lightingService();assert(sent.empty());
 now++;txSuccess=false;lightingService();assert(lightingState.beam.train.left==4);txSuccess=true;
 for(int i=0;i<4;i++){
   now+=9;lightingService();assert(lightingState.beam.train.left==4-i);
   ++now;lightingService();const auto f=sent.back();
   assert(f.can_id==0x249&&f.can_dlc==4&&f.data[1]==0xe0+i&&f.data[0]==leftStalkChecksumPure(f.data,i));
   lightingObserve(P4_BODY,0x249,4,f.data,3,now);
   if(!i)report(1);
 }
 assert(!lightingState.beam.train.left&&lightingState.stalk.ms==100);
 now+=10;lightingService();assert(!lightingState.beam.train.attempts);
 body();lightingService();assert(sent.back().can_id==0x3e9&&sent.back().data[1]==0x11&&sent.back().data[3]==0xa0);
 apSample(1);lightingService();assert(!lightingState.beam.running&&sent.back().data[1]==1);
 reset();apSample(3);testVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;
 assert(lightingConfigSave(lightingAmbientConfig));longBeamButton(false);
 assert(sent.size()==1&&sent.back().can_id==0x3c2&&sent.back().data[5]==0x80);
 button(false);now+=19;lightingService();assert(sent.size()==1);
 ++now;lightingService();assert(sent.size()==2);
 now+=20;report(1);lightingService();assert(sent.size()==3&&!sent.back().data[5]);
 now+=20;report(0);lightingService();assert(sent.size()==4&&sent.back().data[5]==0x80);
 now+=3001;button(false);lightingService();assert(!lightingState.beam.running&&!sent.back().data[5]);
 reset();apSample(3);assert(lightingConfigSave(lightingAmbientConfig));
 rawStalk(2,1);rawStalk(0,2);now+=899;rawStalk(2,3);assert(lightingState.beam.running);
 rawStalk(0,4);++now;rawStalk(2,5);assert(!lightingState.beam.running);

 // Two output paths share one activation. Explicit disable releases both once.
 reset();testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;apSample(3);
 LightingConfig apCfg;apCfg.apBeam=1;assert(lightingConfigSave(apCfg));
 longBeamButton(true);
 assert(sent.size()==2&&sent[0].can_id==0x3e9&&sent[1].can_id==0x3c2);
 now+=20;apCfg.apBeam=0;assert(lightingConfigSave(apCfg));lightingService();
 assert(sent.size()==4&&sent[2].can_id==0x3e9&&!(sent[2].data[1]&0x18u));
 assert(sent[3].can_id==0x3c2&&!(sent[3].data[5]&0xc0u));
 now+=50;lightingService();assert(sent.size()==4);
 // Failed persistence must stop activation but retain each outstanding
 // release independently until accepted, expired or invalidated.
 for(int scenario=0;scenario<5;++scenario){
   reset();testVehicleProfile=VEHICLE_MODEL_3_HIGHLAND;apSample(3);
   apCfg.apBeam=1;assert(lightingConfigSave(apCfg));
   longBeamButton(true);assert(sent.size()==2);
   now+=20;button(false);writeOk=false;
   server.args={{"apForcedHighBeam","0"}};httpFfLightingUpdate();writeOk=true;
   auto &beam=lightingState.beam;
   assert(server.status==503&&!lightingConfigOk&&!beam.running&&!beam.train.left);
   assert(beam.bodyOwned&&beam.buttonOwned);
   if(scenario==1)txSuccess=false;
   if(scenario==2)activeTurn=1;
   if(scenario==3)++canTxBarrierState.epoch;
   if(scenario==4){now+=3001;body();}
   lightingService();
   if(scenario>=3){
     assert(sent.size()==2&&!beam.bodyOwned&&!beam.buttonOwned);continue;
   }
   if(scenario==1){
     assert(beam.bodyOwned&&beam.buttonOwned&&sent.size()==4);
     now+=5;lightingService();assert(sent.size()==4);
     txSuccess=true;now+=15;lightingService();assert(sent.size()==6);
   }else if(scenario==2){
     assert(!beam.bodyOwned&&beam.buttonOwned&&sent.size()==3);
     activeTurn=0;now+=20;lightingService();assert(sent.size()==4);
   }else assert(sent.size()==4);
   assert(!beam.bodyOwned&&!beam.buttonOwned);
   for(size_t i=2;i<sent.size();++i){
     const auto &f=sent[i];
     if(f.can_id==0x3e9)assert(!(f.data[1]&0x18u)&&f.data[7]==teslaAdditiveChecksumPure(0x3e9,f.data));
     else assert(f.can_id==0x3c2&&!(f.data[5]&0xc0u));
   }
   n=sent.size();now+=1000;fresh();body();button(true);lightingService();
   assert(sent.size()==n&&!beam.running);
 }
 // Blinker blocks pushes. No expired template or invalid AP state can start a run.
 reset();apCfg.apBeam=1;assert(lightingConfigSave(apCfg));apSample(1);stalk(2);assert(!lightingState.beam.running);
 apSample(3);stalk(0);stalk(2);stalk(0);report(0);activeTurn=1;now+=120;lightingService();
 assert(sent.empty());activeTurn=0;now+=181;lightingService();assert(sent.empty());
 stalk(0);lightingService();assert(sent.size()==1);
 passive=true;lightingService();passive=false;stalk(0);report(0);lightingService();
 assert(!lightingState.beam.running&&sent.size()==1);
 // Retry budget and cooldown are timed from the start of the last group.
 ApBeamTrain train{};
 for(unsigned group=0;group<20;++group){
   const uint32_t t=100+group*300;
   assert(train.due(t,true,false,0)&&train.left==4);train.left=0;
   assert(!train.due(t+299,true,false,0));
 }
 assert(!train.due(6100,true,false,0)&&train.spent);
 assert(!train.due(6999,true,false,0)&&train.due(7000,true,false,0));

 // Failure and retry of a partial patch must retain unrelated settings.
 reset();LightingConfig savedConfig;savedConfig.fogAuto=1;savedConfig.blind=1;savedConfig.apBeam=1;
 assert(lightingConfigSave(savedConfig));
 server.args={{"highSec","8"}};writeOk=false;httpFfLightingUpdate();assert(server.status==503&&!lightingConfigOk);
 assert(lightingConfigSnapshot().fogAuto&&lightingConfigSnapshot().blind&&lightingConfigSnapshot().apBeam);
 writeOk=true;httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();
 assert(lightingConfigOk&&lightingAmbientConfig.fogAuto&&lightingAmbientConfig.blind&&lightingAmbientConfig.apBeam&&lightingHighSec==8);
 // Interrupted commit followed by reboot keeps the original edit base paused.
 failWriteKey="ltCfgCommit";server.args={{"highSec","9"}};httpFfLightingUpdate();
 assert(server.status==503);failWriteKey="";lightingSettingsLoad();
 assert(!lightingConfigOk&&lightingConfigBaseKnown&&lightingConfigSnapshot().blind&&lightingConfigSnapshot().highSec==8);
 httpFfLightingUpdate();assert(server.status==200);lightingSettingsLoad();
 assert(lightingConfigOk&&lightingAmbientConfig.blind&&lightingHighSec==9);
 // An unreadable original is not a license to overwrite all settings.
 blobs["ltCfgCommit"][0]^=1;lightingSettingsLoad();assert(!lightingConfigOk&&!lightingConfigBaseKnown);
 httpFfLightingUpdate();assert(server.status==503);
 // A sustained episode may not trigger twice after an unrelated save.
 for(bool save:{false,true}){
   reset();LightingConfig c;c.fogAuto=1;c.fogCooldown=10;c.fogWindow=5;c.fogDecelX10=50;
   assert(lightingConfigSave(c));int events=0;
   for(int i=0;i<=120;i++){
     now=100+10*i;if(i%2==0)speedFrame(6000-i*8,i/2);accelFrame(-500,i);
     if(lightingDecelConsume(lightingAutomation.decel,now))++events;
     if(i==55&&save){server.args={{"highSec","8"}};httpFfLightingUpdate();assert(server.status==200);}
   }
   assert(events==1&&lightingAutomation.decel.events==1);
 }

}
