#pragma once
#include <stdint.h>
#include "../tesla_can_fields_pure.h"
#include "../runtime_gate_pure.h"

// Source-specific read-only observation. DBC: opendbc/tesla_model3_party.dbc
// DAS_status (923), 8 bytes, little-endian, counter bits 52..55.
// The checksum candidate is the project's existing additive DAS convention.
// Never assume a same-numbered frame on another physical network is equivalent.
struct LightingBlindObservation {
  uint32_t frames=0, rejected=0, ms=0;
  uint8_t left=3,right=3,counter=0,streak=0;
  bool seen=false, checksumOk=false;
};
static inline void lightingBlindObservePure(LightingBlindObservation &s,
    const uint8_t *data,uint8_t dlc,uint32_t now){
  ++s.frames;
  if(!data||dlc!=8u){++s.rejected;s.streak=0;s.checksumOk=false;return;}
  const uint8_t left=(data[0]>>4)&3u,right=(data[0]>>6)&3u,counter=data[6]>>4;
  const bool checksum=teslaAdditiveChecksumPure(0x39bu,data)==data[7];
  if(checksum&&s.seen&&s.checksumOk&&counter==s.counter&&
     left==s.left&&right==s.right&&uint32_t(now-s.ms)<=500u)return; // duplicate, not freshness
  const bool consecutive=checksum&&s.seen&&s.checksumOk&&
    uint32_t(now-s.ms)<=500u&&counter==((s.counter+1u)&15u);
  s.streak=checksum?(consecutive?(s.streak<3u?s.streak+1u:3u):1u):0u;
  if(!checksum)++s.rejected;
  s.seen=true;s.checksumOk=checksum;s.ms=now;s.left=left;s.right=right;s.counter=counter;
}
static inline bool lightingBlindFreshPure(const LightingBlindObservation &s,uint32_t now){
  return s.seen&&s.checksumOk&&s.streak>=3u&&uint32_t(now-s.ms)<=500u&&
    (s.left!=3u||s.right!=3u);
}
static inline bool lightingBlindWarningPure(const LightingBlindObservation &s,uint32_t now){
  return lightingBlindFreshPure(s,now)&&(s.left==1u||s.left==2u||s.right==1u||s.right==2u);
}

// Fixed-point, bounded window. Input speed is centi-km/h; acceleration is
// tenths of m/s^2. Separate raw counter continuity from downsampling; a repeated
// sample never advances timing or makes an event. No extrapolation.
struct LightingDecelPoint {uint32_t ms=0;int32_t speed=0;};
struct LightingDecelState {
  LightingDecelPoint points[64]={};
  uint8_t count=0,next=0,counter=0;
  bool hasRaw=false,hasRate=false,latched=false,triggered=false,pending=false;
  bool quiet=false;
  uint32_t rawMs=0,lastPointMs=0,triggerMs=0,quietMs=0,events=0,rejected=0;
  int32_t rawSpeed=0,decelX10=0;
};
static inline void lightingDecelClearSamples(LightingDecelState &s){
  s.count=0;s.next=0;s.hasRaw=false;s.hasRate=false;s.pending=false;s.quiet=false;s.decelX10=0;
}
static inline bool lightingDecelFresh(const LightingDecelState &s,uint32_t now){
  return s.hasRaw&&uint32_t(now-s.rawMs)<=200u;
}
// openDBC Tesla DI_speed checksum is byte 0, additive CAN ID and
// payload excluding that byte. Physical Model Y variant acceptance is pending.
static inline uint8_t lightingSpeedChecksumPure(const uint8_t *data){
  uint16_t sum=0x02u+0x57u;
  for(uint8_t i=1;i<8;++i)sum+=data[i];
  return uint8_t(sum);
}
static inline void lightingDecelObservePure(LightingDecelState &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,bool enabled,
    uint8_t minKph,uint8_t thresholdX10,uint8_t window100ms,uint8_t cooldownSec){
  uint16_t raw=0;
  if(!data||dlc!=8u||!nagDecodePartySpeedRawPure(data,dlc,raw)||data[0]!=lightingSpeedChecksumPure(data)){
    ++s.rejected;lightingDecelClearSamples(s);return;
  }
  const int32_t speed=nagPartySpeedKphX100Pure(raw);
  if(speed<0||speed>28500){++s.rejected;lightingDecelClearSamples(s);return;}
  const uint8_t counter=data[1]&15u;
  if(s.hasRaw){
    const uint32_t dt=now-s.rawMs;
    if(counter==s.counter&&speed==s.rawSpeed&&dt<=200u)return;
    const int32_t delta=speed-s.rawSpeed;
    const uint32_t magnitude=uint32_t(delta<0?-delta:delta);
    // A 20 m/s^2 plausibility ceiling, with one quantization step of tolerance.
    if(counter!=((s.counter+1u)&15u)||!dt||dt>200u||
       uint64_t(magnitude)*1000u>uint64_t(7200u)*dt+8000u){
      ++s.rejected;lightingDecelClearSamples(s);
    }
  }
  s.hasRaw=true;s.counter=counter;s.rawMs=now;s.rawSpeed=speed;
  if(s.count&&uint32_t(now-s.lastPointMs)<20u)return;
  s.points[s.next]={now,speed};s.next=(s.next+1u)%64u;
  if(s.count<64u)++s.count;
  s.lastPointMs=now;s.hasRate=false;
  const uint32_t window=uint32_t(window100ms)*100u;
  LightingDecelPoint older={};bool found=false;
  // At least three intervening samples, with an actual elapsed window.
  for(uint8_t i=3;i<s.count;++i){
    const auto &p=s.points[(s.next+64u-1u-i)%64u];
    const uint32_t age=now-p.ms;
    if(age>=window){if(age<=window+200u){older=p;found=true;}break;}
  }
  if(!found)return;
  s.decelX10=int32_t((int64_t(older.speed-speed)*10000)/(360*int64_t(now-older.ms)));
  s.hasRate=true;
  if(s.decelX10<thresholdX10/2){
    if(!s.quiet){s.quiet=true;s.quietMs=now;}
    if(uint32_t(now-s.quietMs)>=window)s.latched=false;
  }else s.quiet=false;
  if(!enabled){s.pending=false;return;}
  if(s.decelX10<thresholdX10||older.speed<int32_t(minKph)*100||s.latched)return;
  // Consume the entire episode even during cooldown. Never issue a delayed
  // event merely because the cooldown expired during an ongoing deceleration.
  s.latched=true;
  if(s.triggered&&uint32_t(now-s.triggerMs)<uint32_t(cooldownSec)*1000u)return;
  s.triggered=true;s.triggerMs=now;s.pending=true;++s.events;
}
static inline bool lightingDecelConsume(LightingDecelState &s,uint32_t now){
  const bool event=s.pending&&lightingDecelFresh(s,now)&&uint32_t(now-s.triggerMs)<=100u;
  s.pending=false;return event;
}
