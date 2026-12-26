#pragma once
#include <stdint.h>
#include <string.h>

// Read-only decoded statuses. No raw byte is a calibrated pedal-strength
// threshold. Only supported, validated signals may contribute to a request.
enum class LightingPedalState : uint8_t { Unknown, Released, Applied, Fault };
struct LightingBrakeSample {
  LightingPedalState pedal=LightingPedalState::Unknown;
  bool valid=false, oemLamp=false;
  int32_t rodMicrometers=0;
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
  if(!d||n!=5){s={};return;}
  s={};s.ms=now;memcpy(s.data,d,5);
  s.pedal=lightingPedalEnum(d[2]&3u);
  const uint16_t raw=((uint32_t(d[4])<<16|uint32_t(d[3])<<8|d[2])>>5)&0xfffu;
  // 0.015625 mm per unit, -5 mm offset. Diagnostic until calibrated.
  s.rodMicrometers=(int32_t(raw)*125+4)/8-5000;
  s.valid=s.pedal==LightingPedalState::Applied||s.pedal==LightingPedalState::Released;
}
struct LightingBrakeDecision {
  bool valid=false, pressed=false, requested=false, deepCalibrated=false;
};
static inline LightingBrakeDecision lightingBrakeDecisionPure(const LightingBrakeSample &esp,
    const LightingBrakeSample &ibst,uint32_t now,uint8_t mode,bool contextFresh,
    uint8_t gear,int32_t speedX100){
  LightingBrakeDecision out;
  const uint32_t delta=esp.ms-ibst.ms;
  const uint32_t distance=delta<=0x7fffffffu?delta:0u-delta;
  out.valid=lightingBrakeSampleFresh(esp,now)&&lightingBrakeSampleFresh(ibst,now)&&
    distance<=150u&&esp.pedal==ibst.pedal;
  out.pressed=out.valid&&esp.pedal==LightingPedalState::Applied;
  // Only add a request to a verified existing OEM brake lamp indication.
  // Deep mode remains unavailable until a vehicle-profile physical threshold
  // is established. Do not substitute an arbitrary raw-byte threshold.
  out.requested=mode==1u&&contextFresh&&gear==4u&&speedX100>800&&out.pressed&&esp.oemLamp;
  return out;
}
