#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <strings.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <initializer_list>
using esp_err_t=int;
constexpr int ESP_OK=0,pdTRUE=1,TWAI_STATE_RUNNING=1,P4_CAN_COUNT=3,P4_BODY=0;
#define pdMS_TO_TICKS(x) (x)
using portMUX_TYPE=int;
#define portMUX_INITIALIZER_UNLOCKED 0
std::map<int*,bool> locks;
void portENTER_CRITICAL(int *p){assert(!locks[p]);locks[p]=true;}void portEXIT_CRITICAL(int*p){assert(locks[p]);locks[p]=false;}
int canTxBarrierMutex=1;bool barrierHeld=false;
int xSemaphoreTake(int,uint32_t){if(barrierHeld)return 0;barrierHeld=true;return 1;}void xSemaphoreGive(int){assert(barrierHeld);barrierHeld=false;}
uint32_t clockMs=0;uint32_t millis(){return clockMs;}void vTaskDelay(int){}
bool vehicleProfileSetupMode=false,vehicleProfileNvsError=false,canSubsystemBusy=false,canTxAdministrativeHold=false,passive=false,routeSupported=true;
int activeVehicleProfile=3;bool p4CanOnline[3]={true,true,true};uint8_t p4CanState[3]={1,1,1};
bool canUsbTxHeld(){return passive;}bool canUsbPassive(){return passive;}bool activeCanAIsBody(){return routeSupported;}bool activeCanBIsChassis(){return routeSupported;}
struct CanFrame{uint8_t bus=255,can_dlc=0,data[8]={};uint32_t can_id=0;};CanFrame last;int sent=0,sendResult=0;
int p4CanSendFrame(const CanFrame *f){assert(barrierHeld);assert(f->bus==0);last=*f;sent++;return sendResult;}
std::vector<uint8_t> blob;bool writeOk=true;
std::map<std::string,std::vector<uint8_t>> nvs;
struct {uint32_t epoch=1;} canTxBarrierState;
bool rejectMarkerRead=false;
struct Preferences{
 bool begin(const char*,bool){return true;}
 bool isKey(const char*k){return nvs.count(k)!=0||(std::string(k)=="autoShiftCfg"&&!blob.empty());}
 const std::vector<uint8_t>& value(const char*k){return std::string(k)=="autoShiftCfg"?blob:nvs[k];}
 size_t getBytesLength(const char*k){return isKey(k)?value(k).size():0;}
 size_t getBytes(const char*k,void*out,size_t n){if((rejectMarkerRead&&std::string(k)=="ss2CfgCommit")||getBytesLength(k)!=n)return 0;memcpy(out,value(k).data(),n);return n;}
 size_t putBytes(const char*k,const void*in,size_t n){if(!writeOk)return 0;auto p=(const uint8_t*)in;nvs[k]={p,p+n};return n;}
 void end(){}
};
class String:public std::string{public:using std::string::string;using std::string::operator+=;String(const std::string&s):std::string(s){}String &operator+=(uint16_t n){append(std::to_string(n));return *this;}String &operator+=(unsigned int n){append(std::to_string(n));return *this;}String &operator+=(unsigned long n){append(std::to_string(n));return *this;}String &operator+=(long n){append(std::to_string(n));return *this;}void toUpperCase(){for(char &c:*this)c=::toupper((unsigned char)c);}};
struct Server{std::map<std::string,String> args;int code=0;String body;bool hasArg(const char*k){return args.count(k);}String arg(const char*k){return args[k];}void sendHeader(const char*,const char*){}void send(int c,const char*,const String &b){code=c;body=b;}}server;
bool activeProfileIsYl(){return activeVehicleProfile==1;}
uint8_t p4CanBusA(){return activeProfileIsYl()?2:0;}
volatile uint32_t gearStalkActionMs=0;
#include "automatic_shift/gear_shift_runtime.h"
#include "automatic_shift/gear_shift_web.h"
using namespace gearhintv12live;
struct AutoFixture {
  Observer o;
  uint32_t now=0,tick=0;
  int gear=1,brake=0xCF,buckle=2,occupancy=2,accel=0,speed=500,wheel=0,angleValidity=1,angleStatus=0;
  int left=0x22,right=0x22,trunk=2,aux=1,skip=-1;
  bool lamp=false, lampSeen=false;
  uint16_t front[6]={500,500,200,500,500,500},rear[6]={500,500,50,500,500,500};
  void emit(uint8_t bus,uint16_t id,uint8_t *d,uint8_t dlc=8,bool ext=false,bool remote=false) {
    const int s=signalIndex(id),cp=checksumPosition(s);
    if(cp>=0&&dlc==8) d[cp]=checksum(id,d,cp);
    o.observe(bus,id,dlc,ext,remote,d,now);clockMs=now;gearHintDisplayObserveRaw(bus,id,dlc,ext,remote,d,canTxBarrierState.epoch,now);
  }
  void frame(int s) {
    if(s==skip) return;
    uint8_t d[8]={};const uint8_t bus=s<=Rear?1:(s==Speed||s==Steering?aux:0);
    if(s==Gear){const uint8_t bytes[]={0,0x32,0x55,0x72,0x95};d[2]=gear>=0&&gear<=4?bytes[gear]:uint8_t(gear<<5);d[4]=accel;}
    if(s==Brake){d[2]=lamp?0x20:0;d[3]=brake;}
    if(s==Speed){d[1]=(speed&15)<<4;d[2]=speed>>4;}
    if(s==Steering){const unsigned raw=wheel+8192;d[2]=raw;d[3]=((raw>>8)&63)|(angleValidity<<6);d[1]=angleStatus<<6;}
    if(s==LeftDoors)d[0]=left;
    if(s==RightDoors){d[0]=right;d[7]=trunk;}
    if(s==Buckle)d[6]=buckle|(occupancy<<2);
    if(s==Front||s==Rear){
      uint64_t word=uint64_t(tick&3)<<54;const auto *v=s==Front?front:rear;
      for(int i=0;i<6;++i)word|=uint64_t(v[i])<<(9*i);
      for(int i=0;i<7;++i)d[i]=word>>(8*i);
    } else if(counterValue(s,d)>=0)d[1]=(d[1]&0xf0)|(tick&15);
    emit(bus,kSignalIds[s],d);
  }
  void step(){for(int s=0;s<SignalCount;++s)frame(s);
    if(lampSeen){uint8_t lampData[8]={uint8_t(lamp?1:0)};clockMs=now;gearHintDisplayObserveRaw(0,0x3e2,8,false,false,lampData,canTxBarrierState.epoch,now);}
    ++tick;now+=40;}
  void run(unsigned count=50){for(unsigned i=0;i<count;++i)step();}
  Result result(bool confirm=false,uint8_t source=0){Config c;c.requireSteering=confirm;return o.result(source,now,true,c);}
};

void tick(AutoFixture &f){f.step();clockMs=f.now;uint8_t t[3]={gearshift::v12Checksum(0,f.tick&15),uint8_t(f.tick&15),1};gearHintDisplayObserveRaw(0,0x229,3,false,false,t,canTxBarrierState.epoch,clockMs);gearShiftServiceTick();}
int main(){
 gearShiftConfigLoad();assert(!gearShiftConfig.enabled);gearshift::Config cfg;cfg.enabled=true;cfg.protocol=gearshift::Protocol::V12;cfg.speedBus=1;
 rejectMarkerRead=true;
 assert(gearShiftConfigSave(cfg)&&gearShiftConfig.enabled);
 rejectMarkerRead=false;
 gearShiftConfig={};gearShiftConfigLoad();assert(gearShiftConfig.enabled&&gearShiftConfig.speedBus==1);
 // Restart with saved permission and no vehicle data must not send anything.
 gearShiftServiceTick();assert(sent==0&&!gearShiftBrakeEpochTracker.releaseSeen());
 // Saved OFF survives restart too.
 auto disabledCfg=cfg;disabledCfg.enabled=false;assert(gearShiftConfigSave(disabledCfg));
 gearShiftConfigLoad();assert(gearShiftConfigReadOk&&!gearShiftConfig.enabled);
 // Import preferences with execution off until the user saves again.
 uint8_t legacyRecord[gearshift::kConfigV6Size]={};
 auto legacyLen=gearshift::serializeConfig(cfg,legacyRecord);
 nvs.clear();blob.assign(legacyRecord,legacyRecord+legacyLen);
 gearShiftConfigLoad();assert(gearShiftConfigReadOk&&!gearShiftConfig.enabled&&gearShiftConfig.speedBus==1);
 // Unsupported vehicle or protocol never arms on load.
 activeVehicleProfile=1;gearShiftConfigLoad();assert(!gearShiftConfig.enabled);
 activeVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;gearShiftConfigLoad();assert(!gearShiftConfig.enabled);
 activeVehicleProfile=3;routeSupported=false;gearShiftConfigLoad();assert(!gearShiftConfig.enabled);
 routeSupported=true;gearShiftConfigLoad();assert(!gearShiftConfig.enabled);
 auto bypassCfg=cfg;bypassCfg.brakeBypass=true;
 legacyLen=gearshift::serializeConfig(bypassCfg,legacyRecord);
 blob.assign(legacyRecord,legacyRecord+legacyLen);gearShiftConfigLoad();
 assert(gearShiftConfigReadOk&&!gearShiftConfig.enabled&&!gearShiftConfig.brakeBypass);
 blob.clear();
 assert(gearShiftConfigSave(cfg));
 for(int profile:{3,2,1}){
   activeVehicleProfile=profile;
   for(uint8_t port=0;port<3;++port){
     auto probe=cfg;probe.speedBus=port;probe.protocol=gearshift::Protocol::Auto;
     assert(gearShiftProfileAvailable(probe)==(!activeProfileIsYl()&&port==gearShiftExpectedSpeedBus(activeProfileIsYl())));
     assert(gearShiftSpeedLogicalBus(activeProfileIsYl(),port)==(port==gearShiftExpectedSpeedBus(activeProfileIsYl())?1:255));
   }
 }
 activeVehicleProfile=3;
 assert(gearHintLogicalBus(1,0x102)==-1&&gearHintLogicalBus(0,0x255)==-1&&gearHintLogicalBus(2,0x229)==-1);
 uint8_t probeLamp[8]={1};gearHintDisplayObserveRaw(0,0x3e2,8,false,false,probeLamp,99,100);assert(!gearShiftBrakeLightObserver.seen);
 // Previously saved incompatible source remains visible and disabled at boot.
 auto invalidSource=cfg;invalidSource.speedBus=2;
 uint8_t record[gearshift::kConfigV6Size]={};
 const size_t recordLen=gearshift::serializeConfig(invalidSource,record);
 nvs.clear();blob.assign(record,record+recordLen);gearShiftConfigLoad();
 assert(gearShiftConfigReadOk&&!gearShiftConfig.enabled&&gearShiftConfig.speedBus==2);
 server.args={{"enabled","1"}};httpGearShiftConfig();assert(server.code==409&&!gearShiftConfig.enabled);
 server.args={{"speedBus","1"}};httpGearShiftConfig();assert(server.code==200&&!gearShiftConfig.enabled);
 assert(gearShiftConfigSave(cfg));
 server.args={{"speedBus","2"}};httpGearShiftConfig();assert(server.code==409&&gearShiftConfig.speedBus==1);
 AutoFixture f;f.brake=0x2f;for(int i=0;i<35;i++)tick(f);
 assert(sent==0);f.brake=0xcf;tick(f);
 assert(gearShiftLastSafety.driverBrake==2&&gearShiftLastSafety.speedValid);
 assert(!gearShiftParkBrakeSync.armed&&gearShiftLastSafety.brakeLamp==-1);
 assert(sent==0); // pedal alone is not independent lamp evidence
 // Independent simulated lamp transition; original one-shot and recovery checks remain.
 f.lampSeen=true;f.lamp=true;tick(f);assert(sent==0);
 f.lamp=false;f.brake=0x2f;for(int i=0;i<10;i++)tick(f);f.brake=0xcf;tick(f);
 // A stale pedal/speed, release or stale lamp cannot be revived by a late ON.
 for(int invalid=0;invalid<4;++invalid){
   assert(gearShiftParkBrakeSync.armed);
   if(invalid==0)f.skip=Brake;
   if(invalid==1)f.skip=Speed;
   if(invalid==2)f.brake=0x2f;
   if(invalid==3)f.lampSeen=false;
   for(int i=0;i<27;++i){tick(f);assert(sent==0);}
   assert(!gearShiftParkBrakeSync.armed);
   f.lampSeen=true;f.lamp=true;f.skip=-1;tick(f);assert(sent==0);
   f.lamp=false;f.brake=0x2f;for(int i=0;i<15;++i)tick(f);
   f.brake=0xcf;tick(f);assert(sent==0);
 }
 // Two BODY reports can cross a service tick. Neither a mismatch nor a
 // missing lamp can authorize TX. Agreement within this press can.
 uint8_t rightLamp[8]={};
 gearHintDisplayObserveRaw(P4_BODY,0x3e3,8,false,false,rightLamp,canTxBarrierState.epoch,f.now);
 f.lamp=true;
 for(int i=0;i<9;i++){tick(f);assert(sent==0);}
 assert(!gearShiftParkBrakeSync.armed);
 rightLamp[0]=1;
 gearHintDisplayObserveRaw(P4_BODY,0x3e3,8,false,false,rightLamp,canTxBarrierState.epoch,f.now);
 tick(f);assert(sent==0); // agreement after the deadline cannot revive a request
 rightLamp[0]=0;
 gearHintDisplayObserveRaw(P4_BODY,0x3e3,8,false,false,rightLamp,canTxBarrierState.epoch,f.now);
 f.lamp=false;f.brake=0x2f;for(int i=0;i<10;i++)tick(f);
 f.brake=0xcf;tick(f);
 // Fresh OFF samples are valid for the same pedal press, even after 400 ms.
 for(int i=0;i<10;i++){tick(f);assert(sent==0&&gearShiftParkBrakeSync.armed);}
 gearHintDisplayObserveRaw(P4_BODY,0x3e3,8,false,false,rightLamp,canTxBarrierState.epoch,f.now);
 f.lamp=true;tick(f);assert(sent==0&&gearShiftParkBrakeSync.armed);
 rightLamp[0]=1;
 gearHintDisplayObserveRaw(P4_BODY,0x3e3,8,false,false,rightLamp,canTxBarrierState.epoch,f.now);
 tick(f);assert(sent==1&&last.can_id==0x229&&last.can_dlc==3);
 f.gear=4;for(int i=0;i<10;i++)tick(f);assert(sent==1&&gearShiftEngine.state.confirmations==1);
 cfg.enabled=false;assert(gearShiftConfigSave(cfg));cfg.enabled=true;assert(gearShiftConfigSave(cfg));for(int i=0;i<10;i++)tick(f);assert(sent==1);
 barrierHeld=true;gearShiftInvalidateInputs();barrierHeld=false;for(int i=0;i<10;i++)tick(f);assert(sent==1);
 passive=true;f.brake=0x2f;for(int i=0;i<10;i++)tick(f);f.brake=0xcf;tick(f);assert(sent==1);passive=false;
 writeOk=false;cfg.enabled=false;assert(!gearShiftConfigSave(cfg)&&!gearShiftConfig.enabled);writeOk=true;
 server.args={{"enabled","0"}};httpGearShiftConfig();assert(server.code==200&&!gearShiftConfig.enabled);
 server.args={{"maxKph","9"}};httpGearShiftConfig();assert(server.code==400);
 server.args.clear();httpGearShiftStatus();assert(server.code==200&&server.body.find("executionEnabled")!=std::string::npos);
 routeSupported=false;server.args={{"enabled","1"}};httpGearShiftConfig();assert(server.code==409);
 routeSupported=true;
 activeVehicleProfile=VEHICLE_MODEL_Y_JUNIPER;
 server.args={{"enabled","1"},{"protocol","V12"}};httpGearShiftConfig();
 assert(server.code==409&&!gearShiftConfig.enabled);
  server.args={{"protocol","AUTO"},{"parkSideThresholdCm","75"},{"parkRearDeltaCm","350"}};
  httpGearShiftConfig();assert(server.code==200);
 assert(server.body.find("\"profileProtocol\":\"V13V14\"")!=std::string::npos);
 gearShiftConfig={};gearShiftConfigLoad();
 assert(gearShiftConfigReadOk && gearShiftConfig.parkSideThresholdCm==75 && gearShiftConfig.parkRearDeltaCm==350);
  server.args={{"brakeBypass","1"}};httpGearShiftConfig();assert(server.code==409&&!gearShiftConfig.brakeBypass);
  server.args={{"shiftLimit","3"},{"scrollEnabled","1"},{"scrollBrakeAuth","1"},
              {"pressParkMode","2"},{"scrollLP","1"},{"scrollLN","2"},{"scrollRP","3"},{"scrollRN","4"}};
  httpGearShiftConfig();assert(server.code==200&&!gearShiftConfig.brakeBypass&&gearShiftConfig.shiftLimit==3&&
      gearShiftConfig.scrollEnabled&&gearShiftConfig.scrollBrakeAuth&&gearShiftConfig.pressParkMode==2&&
      gearShiftConfig.scrollLP==1&&gearShiftConfig.scrollLN==2&&gearShiftConfig.scrollRP==3&&gearShiftConfig.scrollRN==4);
  assert(server.body.find("\"scrollEnabled\":true")!=std::string::npos);
 const auto originalBlob=nvs;
 server.args={{"parkSideThresholdCm","201"},{"parkRearDeltaCm","50"}};httpGearShiftConfig();
 assert(server.code==400 && nvs==originalBlob);
 server.args={{"parkRearDeltaCm","451"}};httpGearShiftConfig();assert(server.code==400 && nvs==originalBlob);
 // A newer record can be edited without losing the source's uninterpreted extension.
 {uint8_t v[gearshift::kConfigV6Size]={};size_t len=0;assert(configtxn::load("features",gearShiftConfigKeys,v,sizeof(v),len)==configtxn::Result::Valid);blob.assign(v,v+len);}
 nvs.clear();blob.resize(28);blob[0]=4;blob[24]=11;blob[25]=22;blob[26]=33;blob[27]=0;gearShiftConfigLoad();
 assert(gearShiftConfigReadOk);
  server.args={{"parkRearDeltaCm","200"}};httpGearShiftConfig();
  assert(server.code==200);
 f.gear=1;f.brake=0x2f;f.lamp=true;
 for(int i=0;i<35;i++)tick(f);
 assert(gearShiftLastPrearm.source==CandidateSource::None && !gearShiftLastPrearm.ready);
 assert(gearShiftLastPrearm.radarAvailable && gearShiftLastSafety.brakeLamp==1);
 httpGearShiftStatus();
 assert(server.body.find("\"sideThresholdCm\":75")!=std::string::npos);
 assert(server.body.find("\"distanceRule\":\"P_REAR_CLOSER_TO_D\"")!=std::string::npos);
 f.lamp=false;tick(f);httpGearShiftLog();
 assert(server.body.find("\"brakeLamp\":1")!=std::string::npos && gearShiftLastSafety.brakeLamp==0);
 f.skip=Brake;f.lampSeen=false;for(int i=0;i<26;i++)tick(f);
 assert(gearShiftLastSafety.brakeLamp==-1);
 httpGearShiftStatus();assert(server.body.find("\"brakeLampRaw\":null")!=std::string::npos);
 server.args={{"parkSteeringFallback","1"}};httpGearShiftConfig();assert(server.code==200);
 f.skip=-1;f.lampSeen=true;f.lamp=false;f.wheel=-250;f.brake=0x2f;for(int i=0;i<5;i++)tick(f);
 f.brake=0xcf;tick(f);f.lamp=true;tick(f);tick(f);httpGearShiftStatus();
 assert(server.body.find("\"parkSteeringHint\":\"D\"")!=std::string::npos && !gearShiftLastDecision.valid);
 server.args={{"parkSideThresholdCm","76"}};httpGearShiftConfig();
 assert(server.code==200);
 // A configuration change invalidates the held steering baseline. It must
 // not authorize another action on the same pedal epoch.
 tick(f);httpGearShiftStatus();assert(!gearShiftLastDecision.valid);
 f.brake=0x2f;f.lamp=false;f.wheel=-250;for(int i=0;i<5;++i)tick(f);
 f.brake=0xcf;tick(f);f.lamp=true;tick(f);
 f.wheel=-50;tick(f);httpGearShiftStatus();
 assert(server.body.find("\"parkSteeringHint\":\"R\"")!=std::string::npos && !gearShiftLastDecision.valid);
 assert(gearShiftLastPrearm.reason==Reason::SteeringCalibrationRequired);
 f.skip=Steering;for(int i=0;i<9;i++)tick(f);httpGearShiftStatus();
 assert(server.body.find("\"parkSteeringHint\":null")!=std::string::npos);
  nvs.clear();blob.resize(32);blob[0]=5;blob[28]=0x0c;gearShiftConfigLoad();assert(!gearShiftConfigReadOk && !gearShiftConfig.enabled);
 assert(sent==1);
 assert(!barrierHeld);puts("PASS: adapted runtime/web compile, actual V12 request, brake hold/disable/recovery interlocks, passive mode, NVS and HTTP validation");
}
