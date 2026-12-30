#pragma once
#include <stdint.h>
#include <string.h>

// Read-only decoded statuses. No raw byte is a calibrated pedal-strength
// threshold. Only supported, validated signals may contribute to a request.
enum class LightingPedalState : uint8_t { Unknown, Released, Applied, Fault };
struct LightingBrakeSample {
  LightingPedalState pedal=LightingPedalState::Unknown;
  bool valid=false, oemLamp=false;
  uint32_t ms=0;
  uint8_t counter=0, data[8]={};
};
static inline LightingPedalState lightingPedalEnum(uint8_t x){
  switch(x){case 1:return LightingPedalState::Released;case 2:return LightingPedalState::Applied;
    case 3:return LightingPedalState::Fault;default:return LightingPedalState::Unknown;}
}
static inline bool lightingBrakeSampleFresh(const LightingBrakeSample &s,uint32_t now){
  return s.valid&&s.ms&&uint32_t(now-s.ms)<=300u;
}
static inline void lightingBrakeObserveEsp(LightingBrakeSample &s,const uint8_t *d,uint8_t n,uint32_t now){
  if(!d||n!=8){s={};return;}
  unsigned sum=0x45u+0x01u;for(uint8_t i=1;i<8;++i)sum+=d[i];
  if(uint8_t(sum)!=d[0]){s={};return;}
  const uint8_t counter=d[1]&15u;
  if(s.ms&&counter==s.counter){
    if(memcmp(s.data,d,8)!=0)s={};
    return; // replay cannot renew the sample's freshness
  }
  s={};s.ms=now;s.counter=counter;memcpy(s.data,d,8);
  // Driver state as validated in the existing gear-hint receiver; lamp
  // signal is a separate DBC field, not the driver-state bit.
  s.pedal=lightingPedalEnum((d[3]>>5)&3u);
  s.oemLamp=(d[2]&0x20u)!=0;
  s.valid=s.pedal==LightingPedalState::Applied||s.pedal==LightingPedalState::Released;
}
static inline void lightingBrakeObserveIbst(LightingBrakeSample &s,const uint8_t *d,uint8_t n,uint32_t now){
  if(!d||(n!=3&&n!=5)){s={};return;}
  s={};s.ms=now;memcpy(s.data,d,n);
  s.pedal=lightingPedalEnum(d[2]&3u);
  s.valid=s.pedal==LightingPedalState::Applied||s.pedal==LightingPedalState::Released;
}
// ESP32-P4-3Can v1.2.2 hard-brake profile. The pressure proxy is a
// raw threshold (30 + 38), not a measured pressure in calibrated units.
struct LightingBrakeContext {
  uint32_t accelMs=0, lampMs[2]={}, lastHardMs=0;
  int16_t accelX100=0;
  uint8_t accelCounter=0;
  bool accelValid=false, lampOn[2]={}, holding=false;
};
static inline bool lightingDecodeDriveAccelPure(const uint8_t *d,uint8_t n,int16_t &value,uint8_t *gearOut=nullptr){
  if(gearOut)*gearOut=0;
  if(!d||n!=8)return false;
  unsigned sum=0x19u;
  for(unsigned i=1;i<8;i++)sum+=d[i];
  if(uint8_t(sum)!=d[0])return false;
  const uint8_t gear=(d[2]>>5)&7u;
  if(gearOut&&gear>=1u&&gear<=4u)*gearOut=gear;
  if(gear!=4u)return false;
  // DI_systemStatus signed 12-bit longitudinal acceleration, 0.01 m/s².
  // Preserve the unavailable code (-2048) for caller-specific counter handling.
  const int raw=(int(d[7])<<4)|(d[6]>>4);
  value=int16_t(raw>=2048?raw-4096:raw);
  return true;
}
static inline void lightingObserveAcceleration(LightingBrakeContext &c,
    const uint8_t *d,uint8_t n,uint32_t now){
  int16_t value=0;
  if(!lightingDecodeDriveAccelPure(d,n,value)){c.accelValid=false;return;}
  const uint8_t counter=d[1]&15u;
  if(c.accelMs&&counter==c.accelCounter&&uint32_t(now-c.accelMs)<=300u){
    if(value!=c.accelX100)c.accelValid=false;
    return;
  }
  c.accelCounter=counter;c.accelMs=now;c.accelX100=int16_t(value);
  c.accelValid=value!=-2048;
}
static inline bool lightingBodyBrakeLamp(const LightingBrakeContext &c,uint32_t now){
  bool on=false;
  for(unsigned i=0;i<2;++i){
    if(!c.lampMs[i]||uint32_t(now-c.lampMs[i])>300u)continue;
    if(!c.lampOn[i])return false;
    on=true;
  }
  return on;
}
struct LightingBrakeDecision {
  bool valid=false, pressed=false, requested=false;
  bool espApplied=false, ibstApplied=false, hardTrigger=false;
};
static inline LightingBrakeDecision lightingBrakeDecisionPure(const LightingBrakeSample &esp,
    const LightingBrakeSample &ibst,uint32_t now,uint8_t mode,bool contextFresh,
    uint8_t gear,int32_t speedX100,const LightingBrakeContext &ctx=LightingBrakeContext{}){
  LightingBrakeDecision out;
  const bool espFresh=lightingBrakeSampleFresh(esp,now);
  const bool ibstFresh=lightingBrakeSampleFresh(ibst,now);
  out.valid=espFresh||ibstFresh;
  out.espApplied=espFresh&&esp.pedal==LightingPedalState::Applied;
  out.ibstApplied=ibstFresh&&ibst.pedal==LightingPedalState::Applied;
  out.pressed=out.espApplied||out.ibstApplied;
  if(!contextFresh||gear!=4u||!out.valid)return out;
  if(mode==1u){
    // Keep independent OEM lamp confirmation even on IBST-only vehicles.
    const bool lamp=(espFresh&&esp.oemLamp)||lightingBodyBrakeLamp(ctx,now);
    out.requested=speedX100>800&&out.pressed&&lamp;
  }else if(mode==2u&&speedX100>=800){
    const bool decel=ctx.accelValid&&uint32_t(now-ctx.accelMs)<=300u&&ctx.accelX100<=-450;
    const bool pressure=out.espApplied&&esp.data[5]>=68u&&esp.data[5]!=0xffu;
    out.hardTrigger=out.pressed&&speedX100>=3500&&(decel||pressure);
    // Rolling hold, including a valid release. Lost input cancels immediately.
    out.requested=out.hardTrigger||(ctx.holding&&uint32_t(now-ctx.lastHardMs)<1200u);
  }
  return out;
}
