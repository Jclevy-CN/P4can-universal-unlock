# Compile the production decision and final-admission functions with a simulated clock.
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root/'vehicle_logic.h').read_text(encoding='utf8')

def function(signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start)+2]

fixture = r'''#include <initializer_list>

#include <cassert>
#include <cstring>
#include "pedal_map_session_pure.h"
#include "runtime_gate_pure.h"
#include "tesla_can_fields_pure.h"
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
bool supported=true,apDriveProfileEnabled=true,dasAutopilotStateValid=true,pedalMapStockValid,pedalMapStockDataValid;
uint8_t dasAutopilotState4,apDriveProfileRegenRaw,pedalMapStockRaw,pedalMapStockData[8];
uint32_t pedalMapStockMs,pedalMapBlocked;
auto pedalMapSession=pedalMapSessionInitialPure();
bool activeProfileApDriveProfileSupported(){return supported;}
bool summonLoadSheddingActive(){return false;}
bool twaiNonSummonAdmissionOpen(){return true;}
uint32_t tick=100;uint32_t millis(){return tick;}
uint32_t canTxEpochSnapshot(){return 1;}
constexpr uint32_t R79_AP_DAS_FRESH_MS=3000;
struct CanFrame {uint32_t can_id;uint8_t can_dlc,data[8];};
struct twai_message_t {uint32_t identifier;uint8_t data_length_code,data[8],flags,extd,rtr;};
using esp_err_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,CAN_TX_FRESH_BOTH=3,UI_POWERTRAIN_ID=0x334;
uint32_t pedalMapTxOk,pedalMapTxFail,pedalMapImmediateTxOk,pedalMapImmediateTxFail;
uint32_t pedalMapFollowTxOk,pedalMapFollowTxFail,apDriveProfileTxOk,apDriveProfileTxFail;
uint32_t nativeATxOk,nativeATxFail,nativeATxFailConsecutive;
bool yl=false,expireBeforeSend=false;
bool activeProfileIsYl(){return yl;}
bool activeCanAIsBody(){return !yl;}
bool canTxNativeASendValidated(CanFrame *msg,uint32_t epoch,bool (*check)(CanFrame*,void*),void *ctx,int &err){
  if(expireBeforeSend)tick+=3001;
  const bool allowed=epoch==1&&check(msg,ctx);
  err=allowed?ESP_OK:ESP_FAIL;
  return allowed;
}
int canTxTwaiTransmitValidated(twai_message_t *msg,uint32_t epoch,uint8_t mask,
                               bool (*check)(twai_message_t*,void*),void *ctx){
  if(expireBeforeSend)tick+=3001;
  return epoch==1&&mask==3&&check(msg,ctx)?ESP_OK:ESP_FAIL;
}
bool activeProfilePedalMapSupported(){return supported;}
constexpr uint32_t PEDAL_MAP_STOCK_FRESH_MS=1500;
'''
for signature in ('static inline void setBit(', 'static inline uint32_t readBitsLE(',
                  'static inline void writeBitsLE(', 'static uint8_t ui334Checksum('):
    fixture += function(signature)+'\n'
fixture += source[source.index('static constexpr uint32_t PEDAL_DAS_FRESH_MS'):source.index('static uint8_t ui334Checksum(')]
for signature in ('static bool pedalMapTransmitImmediateFromCache(', 'static bool pedalMapObserveAndPrepare(',
                  'static void handlePedalMap334OnCanA(', 'static void handlePedalMap334OnCanB('):
    fixture += function(signature)+'\n'
fixture += r'''
int main(){
 uint8_t src[8]={32,0,7},out[8]={};
 PedalApproval plan{};bool ap=false;
 auto run=[&](int state){dasAutopilotState4=state;return pedalMapObserveAndPrepare(src,8,out,1,tick,plan,true,ap);};
 pedalDasMs=tick;pedalDasEpoch=1;
 assert(pedalMapSessionSetTargetPure(pedalMapSession,1,2));
 for(int raw:{1,10,20}){
   apDriveProfileRegenRaw=raw;
   for(int state:{3,4,5}){
     assert(run(state)&&ap&&out[2]==raw&&readBitsLE(out,5,2)==0);
     assert(pedalValidateA(nullptr,&plan)&&pedalValidateB(nullptr,&plan));
   }
   assert(!run(6));
   assert(run(1)&&!ap&&out[2]==7&&readBitsLE(out,5,2)==2);
 }
 assert(run(3));assert(apDriveProfileGateOpen());
 apDriveProfileEnabled=false;assert(!pedalApprovalCurrent(&plan));
 apDriveProfileEnabled=true;
 assert(run(3));++pedalOwnershipRevision;assert(!pedalApprovalCurrent(&plan));
 assert(run(3));dasAutopilotState4=1;assert(!pedalApprovalCurrent(&plan));
 assert(run(3));apDriveProfileRegenRaw=10;assert(!pedalApprovalCurrent(&plan));
 assert(run(3));pedalDasEpoch=2;assert(!pedalApprovalCurrent(&plan)&&!run(3));
 pedalDasEpoch=1;tick+=3000;assert(run(3));tick++;
 assert(!pedalApprovalCurrent(&plan)&&!run(3)&&!run(1)&&!manualDrivingGateOpen());
 tick=100;assert(!run(1)); // an expired observation cannot revive after a complete wrap
 pedalDasEpoch=1;pedalDasMs=tick;assert(run(1)&&pedalApprovalCurrent(&plan));
 ++pedalTemplateRevision;assert(!pedalApprovalCurrent(&plan));assert(run(1));
 pedalMapSessionOnGearTransitionPure(pedalMapSession,4,1);
 assert(!pedalApprovalCurrent(&plan)&&!run(1));
 tick=12;pedalDasMs=UINT32_MAX-20;assert(run(4));
 dasAutopilotStateValid=false;assert(!pedalApprovalCurrent(&plan));
 dasAutopilotStateValid=true;
 CanFrame a{};a.can_dlc=8;memcpy(a.data,src,8);
 twai_message_t b{};b.data_length_code=8;memcpy(b.data,src,8);
 for(bool busB:{false,true}){
   yl=busB;
   auto observe=[&](uint32_t epoch){
     if(yl)handlePedalMap334OnCanB(b,epoch,tick);
     else handlePedalMap334OnCanA(a,epoch,tick);
   };
   const auto before=pedalMapTxOk;
   pedalDasMs=tick;observe(2);assert(pedalMapTxOk==before);
   observe(1);assert(pedalMapTxOk==before+1);
   expireBeforeSend=true;observe(1);assert(pedalMapTxOk==before+1);
   expireBeforeSend=false;dasAutopilotState4=1;pedalDasMs=tick;
   assert(pedalMapSessionSetTargetPure(pedalMapSession,1,2));
   observe(1);assert(pedalMapTxOk==before+2);
   assert(pedalMapTransmitImmediateFromCache(2));
   expireBeforeSend=true;assert(!pedalMapTransmitImmediateFromCache(2));
   expireBeforeSend=false;dasAutopilotState4=4;
 }

}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/('pedal-test.exe' if os.name=='nt' else 'pedal-test')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-I',str(root),'-x','c++','-','-o',str(exe)],
                   input=fixture,text=True,check=True)
    subprocess.run([str(exe)],check=True)
print('PASS pedal ownership, freshness, wraparound and final admission')
