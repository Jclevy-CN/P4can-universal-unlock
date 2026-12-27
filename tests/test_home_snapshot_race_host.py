"""Replay a CAN RX tick between HOME's clock sample and bus timestamp reads."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'web_api.h').read_text(encoding='utf-8')

def function(signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]

functions = function('static bool homeBusReadyForStatus(') + '\n' + function('static void homeVehicleWriteStatus(')
core = (ROOT / 'can_core.h').read_text(encoding='utf-8')
start = core.index('static uint32_t canTxEpochSnapshot() {')
tx = core[start:core.index('\n}', start)+2]
fixture = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include "home_vehicle_status_pure.h"
constexpr uint8_t P4_CHASSIS=1,P4_PARTY=2;
constexpr uint32_t CAN_TRAFFIC_UI_FRESH_MS=1500,NAG_SPEED_FRESH_MS=500;
constexpr int TWAI_STATE_RUNNING=1,NAG_METHOD_TORQUE_PURE=0;
constexpr uint8_t TESLA_GEAR_INVALID=0xff;
bool canSubsystemBusy=false,vehicleProfileSetupMode=false,vehicleProfileNvsError=false;
bool profile=true,yl=false,torqueSupported=true;
bool p4CanOnline[3]={true,true,true};int p4CanState[3]={1,1,1};
volatile uint32_t p4CanLastRxMs[3]={};
uint32_t clockMs=1000,epoch=3;unsigned epochReads=0;bool crossRxTick=false,invalidateEpoch=false;
uint32_t millis(){return clockMs;}
uint32_t readRx(const volatile uint32_t *p,int){
  // RX task runs after the serializer sampled observedNow. A new frame is
  // newer than that old sample, but is never newer than the live clock.
  if(crossRxTick){++clockMs;for(auto &stamp:p4CanLastRxMs)stamp=clockMs;}
  return *p;
}
#define __atomic_load_n(p,o) readRx(p,o)
int canTxBarrierMutex=1;
constexpr int pdTRUE=1;
bool txBusy=false;
int xSemaphoreTake(int,int){return !txBusy;}
void xSemaphoreGive(int){}
struct {uint32_t epoch=3;} canTxBarrierState;
''' + tx + r'''
uint32_t homeStatusEpochSnapshot(){return invalidateEpoch&&++epochReads>1?epoch+1:epoch;}
int gearHintDisplayMux=1,nagCtxMux=2,stateMux=3,nagCfgMux=4;
void portENTER_CRITICAL(int*){}void portEXIT_CRITICAL(int*){}
gearhintv12live::Inputs input;
struct {gearhintv12live::Inputs inputs(uint8_t,uint32_t,bool){return input;}} gearHintV12LiveObserver;
struct NagContext{
  bool vehicleSpeedValid=false;uint32_t lastVehicleSpeedMs=0,homeTorqueObservedMs=0;
  uint16_t vehicleSpeedRaw=0;int homeTorqueCenti=-4;
} nagCtx;
struct {uint8_t method=0;uint16_t targetId=0x370;} nagCfg;
bool gearShiftProfileSupported(){return profile;}
bool activeProfileNagTorqueSupported(){return torqueSupported;}
bool activeProfileIsYl(){return yl;}
int32_t nagPartySpeedKphX100Pure(uint16_t raw){return int32_t(raw)*8-4000;}
bool r79FreshGearRawLocked(uint32_t,uint8_t&){return false;}
const char *r79GearName(uint8_t gear){return gear==1?"P":gear==4?"D":"UNKNOWN";}
struct JsonWriterArduino{
  std::map<std::string,std::string> fields;
  void beginObject(const char*){}void endObject(){}
  void raw(const char *k,const char *v){fields[k]=v;}
  void string(const char *k,const char *v){fields[k]=v;}
  void boolean(const char *k,bool v){fields[k]=v?"true":"false";}
  void fixed(const char *k,int32_t v,unsigned){fields[k]=std::to_string(v);}
};
''' + functions + r'''
void fresh(){
  epochReads=0;
  for(auto &t:input.tracks){t={};t.seen=t.valid=true;t.frame.dlc=8;t.frame.observedMs=clockMs;}
  input.gear=1;input.driverBrake=1;input.speedCentiKph=0;input.wheelAngleDeci=-436;
  input.tracks[gearhintv12live::Speed].frame.data[1]=0x40;
  input.tracks[gearhintv12live::Speed].frame.data[2]=0x1f;
  nagCtx.homeTorqueObservedMs=clockMs;
  for(auto &stamp:p4CanLastRxMs)stamp=clockMs;
}
auto snapshot(){JsonWriterArduino jw;homeVehicleWriteStatus(jw);return jw.fields;}
void live(){auto f=snapshot();assert(f["gear"]=="P"&&f["brakePressed"]=="false"&&
  f["speedKph"]=="0"&&f["steeringDeg"]=="-436"&&f["torqueNm"]=="-4");}
void unknown(){for(auto &field:snapshot())assert(field.second=="null");}
int main(){
  fresh();live();
  txBusy=true;
  assert(canTxEpochSnapshot()==0);
  live();
  txBusy=false;
  // Regression from the recording: healthy high-rate buses must not cause
  // every card to alternate between valid values and null on a clock tick.
  crossRxTick=true;
  for(unsigned poll=0;poll<1000;poll++){clockMs+=250;fresh();live();}
  crossRxTick=false;
  // Genuine faults, setup, stale signals and epoch changes remain unknown.
  fresh();canSubsystemBusy=true;unknown();canSubsystemBusy=false;
  vehicleProfileSetupMode=true;unknown();vehicleProfileSetupMode=false;
  vehicleProfileNvsError=true;unknown();vehicleProfileNvsError=false;
  p4CanOnline[1]=p4CanOnline[2]=false;unknown();p4CanOnline[1]=p4CanOnline[2]=true;
  p4CanState[1]=p4CanState[2]=2;unknown();p4CanState[1]=p4CanState[2]=1;
  fresh();clockMs+=1501;unknown();
  fresh();clockMs+=501;unknown();
  fresh();epoch=0;unknown();epoch=3;
  fresh();invalidateEpoch=true;unknown();invalidateEpoch=false;
  // Inclusive bus freshness boundary, unknown source and clock rollover.
  fresh();p4CanLastRxMs[1]=p4CanLastRxMs[2]=clockMs-1500;live();
  p4CanLastRxMs[1]=p4CanLastRxMs[2]=clockMs-1501;unknown();
  p4CanLastRxMs[1]=p4CanLastRxMs[2]=0;unknown();
  clockMs=0xfffffff0u;fresh();clockMs=5;live();
  clockMs=0xfffffff0u;crossRxTick=true;fresh();live();crossRxTick=false;
  // One invalid signal clears only its card, without hiding other real data.
  clockMs=1000;fresh();input.tracks[gearhintv12live::Gear].valid=false;
  auto f=snapshot();assert(f["gear"]=="null"&&f["brakePressed"]=="false"&&f["torqueNm"]=="-4");
  puts("PASS production HOME serializer: 1000 concurrent-RX polls, real invalidation, freshness and wrap");
}
'''
with tempfile.TemporaryDirectory() as td:
    src = Path(td) / 'home-race.cpp'
    exe = Path(td) / ('home-race.exe' if os.name == 'nt' else 'home-race')
    src.write_text(fixture, encoding='utf-8')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', '-Wall', '-Wextra',
                    '-Werror', '-Wno-misleading-indentation', '-I' + str(ROOT),
                    str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
