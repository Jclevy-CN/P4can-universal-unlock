#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <cstdio>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0,ESP_ERR_INVALID_STATE=-1,CAN_TX_FRESH_BOTH=3;
constexpr uint8_t P4_CHASSIS=1,P4_BODY=0,P4_PARTY=2;
#define pdMS_TO_TICKS(x) (x)
int canTxBarrierMutex=1;bool held=false,canTxAdministrativeHold=false,twaiReady=true,passive=false,ready=true,admission=true,fresh=true;
bool ylProfile=false;bool activeProfileIsYl(){return ylProfile;}
uint32_t now=100;struct{uint32_t epoch=3;}canTxBarrierState;
void portENTER_CRITICAL(int*){}void portEXIT_CRITICAL(int*){}
int xSemaphoreTake(int,int){if(held)return 0;held=true;return 1;}void xSemaphoreGive(int){assert(held);held=false;}
uint32_t millis(){return now;}bool canUsbPassive(){return passive;}bool p4CanAllRunning(){return ready;}
uint8_t route=1;uint8_t p4CanBusB(){return route;}bool twaiNonSummonAdmissionOpen(){return admission;}
template<class T>bool canTxBarrierAllowsMaskedPure(T,uint32_t e,int){return e==3&&fresh;}
struct twai_message_t{uint32_t identifier=0x3fd,flags=0;uint8_t data_length_code=8,data[8]={};};
struct CanFrame{uint32_t can_id=0x3fd;uint8_t can_dlc=8,bus=1,data[8]={};};
uint8_t last[8],lastBus=255,lastDlc=0;uint32_t lastId=0;int sent=0,sendResult=0;
int p4CanSendB(const twai_message_t*f,int){assert(held);memcpy(last,f->data,8);sent++;return 0;}
constexpr uint8_t P4_CAN_TX_SOURCE_TLSSC_RESTORE=0xf1u;
int p4CanSendFrame(const CanFrame*f,uint8_t source=0){assert(source==0||source==P4_CAN_TX_SOURCE_TLSSC_RESTORE);assert(held);lastBus=f->bus;lastId=f->can_id;lastDlc=f->can_dlc;memcpy(last,f->data,8);sent++;return sendResult;}
void canBTraceRecordTx(const twai_message_t*,int){}
#include <map>
#include <string>
bool writeOk=true;std::map<std::string,bool> nvs;
struct Preferences{bool begin(const char*,bool){return true;}bool getBool(const char*k,bool d){return nvs.count(k)?nvs[k]:d;}size_t putBool(const char*k,bool v){if(!writeOk)return 0;nvs[k]=v;return sizeof(bool);}void end(){}};
uint8_t activeVehicleProfile=3;bool vehicleProfileValid(uint8_t id){return id>=1&&id<=5;}
int stateMux=0;bool apKnown=true,dasAutopilotStateValid=true;uint8_t dasAutopilotState4=0;
bool r79ApDasFreshLocked(uint32_t){return apKnown;}
bool dasStateApActivePure(bool valid,uint8_t state){return valid&&state>=3&&state<=6;}

uint32_t canTxEpochSnapshot(){return canTxBarrierState.epoch;}
#include "service_settings.h"
int main(){
 assert(serviceSettingsEnter()==ESP_OK && sent==1 && lastBus==P4_BODY && lastId==0x339 && lastDlc==8);
 for(int i=0;i<8;i++)assert(last[i]==(i==5?0x80:0));
 passive=true;assert(serviceSettingsEnter()!=ESP_OK);passive=false;
 ready=false;assert(serviceSettingsEnter()!=ESP_OK);ready=true;
 canTxAdministrativeHold=true;assert(serviceSettingsEnter()!=ESP_OK);canTxAdministrativeHold=false;
 canTxBarrierState.epoch=0;assert(serviceSettingsEnter()!=ESP_OK);
 assert(sent==1 && !held);
}
