#pragma once
#include <stdint.h>
#include "lighting_brake_state_pure.h"
#include "../tesla_can_fields_pure.h"
#include "../runtime_gate_pure.h"

// joshwardell/model3dbc Model3CAN.dbc: ChassisBus UI_solarData,
// UI_isSunUp = 25|2@1+. This is solar position, not ambient illuminance.
static constexpr uint32_t LIGHTING_SOLAR_MAX_AGE_MS = 30000u;
struct LightingSolarObservation {
  uint32_t frames=0, ms=0;
  uint8_t state=3;
};
static inline void lightingSolarObservePure(LightingSolarObservation &s,
    const uint8_t *data,uint8_t dlc,uint32_t now){
  if(s.frames!=UINT32_MAX)++s.frames;
  s.ms=now;
  s.state=data&&dlc==8u?uint8_t((data[3]>>1)&3u):3u;
}
static inline bool lightingSolarKnownPure(const LightingSolarObservation &s,uint32_t now){
  return s.frames&&s.state<=1u&&uint32_t(now-s.ms)<=LIGHTING_SOLAR_MAX_AGE_MS;
}

// Source-specific read-only observation. DBC: opendbc/tesla_model3_party.dbc
// DAS_status (923), 8 bytes, little-endian, counter bits 52..55.
// The checksum candidate is the project's existing additive DAS convention.
// Never assume a same-numbered frame on another physical network is equivalent.
struct LightingBlindObservation {
  uint32_t frames=0, rejected=0, ms=0;
  uint8_t left=3,right=3,counter=0,streak=0;
  bool seen=false, checksumOk=false;
  uint32_t jumps=0, tolerated=0;
  uint8_t gapRecovery=0;
  // Hold state can only preserve an existing owned warning, never start one.
  uint32_t confirmedMs[2]={};
  uint8_t confirmedSides=0;
  uint32_t clearSince[2]={};
  uint8_t clearCount[2]={};
  uint8_t releaseReason[2]={}; // 1: confirmed clear; 2: signal expired
  uint8_t lastFault=0; // 1 length, 2 checksum, 3 counter, 4 unavailable
  uint32_t lastFaultMs=0;
};
static inline void lightingBlindObservePure(LightingBlindObservation &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,uint32_t clearMs){
  ++s.frames;
  if(!data||dlc!=8u){++s.rejected;s.lastFault=1;s.lastFaultMs=now;s.clearCount[0]=s.clearCount[1]=0;s.streak=0;s.checksumOk=false;return;}
  const uint8_t left=(data[0]>>4)&3u,right=(data[0]>>6)&3u,counter=data[6]>>4;
  const bool checksum=teslaAdditiveChecksumPure(0x39bu,data)==data[7];
  if(checksum&&s.seen&&s.checksumOk&&counter==s.counter&&
     left==s.left&&right==s.right&&uint32_t(now-s.ms)<=500u)return; // duplicate, not freshness
  const bool consecutive=checksum&&s.seen&&s.checksumOk&&
    uint32_t(now-s.ms)<=500u&&counter==((s.counter+1u)&15u);
  // Allow one missing counter only while the same confirmed warning persists.
  // Require two normal steps before rearming. Never extrapolate a stale value.
  const bool jump=checksum&&s.seen&&s.checksumOk&&counter!=((s.counter+1u)&15u);
  if(jump)++s.jumps;
  if(!checksum||jump||left==3u||right==3u){
    s.lastFault=!checksum?2u:jump?3u:4u;s.lastFaultMs=now;
  }
  const bool bridge=jump&&!s.gapRecovery&&s.streak>=3u&&counter==((s.counter+2u)&15u)&&
    uint32_t(now-s.ms)<=500u&&left==s.left&&right==s.right&&
    (left==1u||left==2u||right==1u||right==2u);
  if(bridge){++s.tolerated;s.gapRecovery=2;}
  else if(!consecutive)s.gapRecovery=0;
  else if(s.gapRecovery)--s.gapRecovery;
  s.streak=bridge?3u:checksum?(consecutive?(s.streak<3u?s.streak+1u:3u):1u):0u;
  if(!checksum)++s.rejected;
  for(unsigned i=0;i<2;++i){
    const uint8_t value=i?right:left;
    const uint8_t bit=uint8_t(1u<<i);
    if(checksum&&s.streak>=3u&&(value==1u||value==2u)){
      s.confirmedSides|=bit;s.confirmedMs[i]=now;s.clearCount[i]=0;s.releaseReason[i]=0;
    }else if((s.confirmedSides&bit)&&checksum&&consecutive&&value==0u){
      if(!s.clearCount[i])s.clearSince[i]=now;
      if(s.clearCount[i]<255u)++s.clearCount[i];
      if(s.clearCount[i]>=3u&&uint32_t(now-s.clearSince[i])>=clearMs){
        s.confirmedSides&=~bit;s.releaseReason[i]=1u;s.clearCount[i]=0;
      }
    }else{
      s.clearCount[i]=0;
    }
  }
  s.seen=true;s.checksumOk=checksum;s.ms=now;s.left=left;s.right=right;s.counter=counter;
}
static inline bool lightingBlindFreshPure(const LightingBlindObservation &s,uint32_t now){
  return s.seen&&s.checksumOk&&s.streak>=3u&&uint32_t(now-s.ms)<=500u&&
    (s.left!=3u||s.right!=3u);
}
static inline bool lightingBlindWarningPure(const LightingBlindObservation &s,uint32_t now){
  return lightingBlindFreshPure(s,now)&&(s.left==1u||s.left==2u||s.right==1u||s.right==2u);
}

// PARTY speed qualifies the start of an episode. Only CHASSIS DI_systemStatus
// advances confirmation and rearm. Neither stream can refresh the other.
static constexpr uint32_t LIGHTING_ACCEL_MAX_AGE_MS=50u;
// One primary reason per rejected sample; non-D and tolerated samples
// remain separate from the existing rejection total.
enum class LightingDecelReject : uint8_t {
  SpeedLength, SpeedUnavailable, SpeedChecksum, SpeedRange, SpeedCounter,
  SpeedTimestamp, SpeedGap, SpeedPlausibility, AccelLength, AccelChecksum,
  AccelUnavailable, AccelCounter, AccelGap, SpeedNegative, Count
};
static constexpr uint8_t LIGHTING_DECEL_REASON_COUNT=uint8_t(LightingDecelReject::Count);
static inline const char *lightingDecelReasonName(LightingDecelReject reason){
  static constexpr const char *names[]={
    "speedLength","speedUnavailable","speedChecksum","speedRange","speedCounter",
    "speedTimestamp","speedGap","speedPlausibility","accelLength","accelChecksum",
    "accelUnavailable","accelCounter","accelGap","speedNegative"};
  static_assert(sizeof(names)/sizeof(names[0])==LIGHTING_DECEL_REASON_COUNT,"reason count");
  const uint8_t i=uint8_t(reason);
  return i<LIGHTING_DECEL_REASON_COUNT?names[i]:"none";
}
struct LightingDecelDiagnostics {
  uint32_t speedRx=0,accelRx=0,nonDrive=0,speedDuplicate=0,accelDuplicate=0;
  uint32_t speedGapTolerated=0,speedCoalesced=0;
  uint32_t speedSnaDrive=0,speedSnaNonDrive=0,speedSnaUnknown=0;
  uint16_t lastAbnormalSpeedRaw=UINT16_MAX,lastNegativeRaw=UINT16_MAX;
  uint8_t lastAbnormalGear=0,lastNegativeGear=0;
  uint32_t rejectedByReason[LIGHTING_DECEL_REASON_COUNT]={};
  LightingDecelReject lastReason=LightingDecelReject::Count;
  uint32_t lastRejectMs=0;
  LightingDecelReject lastAbnormalReason=LightingDecelReject::Count;
  LightingDecelReject lastUnavailableReason=LightingDecelReject::Count;
  uint32_t lastAbnormalMs=0,lastUnavailableMs=0;
  uint32_t unavailable() const {
    return rejectedByReason[uint8_t(LightingDecelReject::SpeedUnavailable)]+
      rejectedByReason[uint8_t(LightingDecelReject::AccelUnavailable)];
  }
  uint32_t abnormal() const {
    uint32_t count=0;
    for(uint8_t i=0;i<LIGHTING_DECEL_REASON_COUNT;++i)
      if(i!=uint8_t(LightingDecelReject::SpeedNegative)&&i!=uint8_t(LightingDecelReject::SpeedUnavailable)&&i!=uint8_t(LightingDecelReject::AccelUnavailable))
        count+=rejectedByReason[i];
    return count;
  }
};
// Read-only comparison. Adjacent windows use actual speed timestamps.
// Keep signed centi-m/s^2 (positive means slowing down) for both channels.
struct LightingDecelComparison {
  struct Pair {
    int32_t speed=0,accel=0;
    uint32_t endMs=0,duration=0;
    bool paired=false;
  };
  Pair latest={},peak={};
  uint32_t startMs=0,integratedMs=0,pairs=0;
  int32_t startSpeed=0,area=0;
  bool started=false,tracking=false;
  void breakAccel(){tracking=false;latest.paired=false;}
  void breakSpeed(){started=false;tracking=false;latest=Pair{};}
  static int32_t rounded(int32_t n,int32_t d){
    return (n+(n<0?-d/2:d/2))/d;
  }
  // Hold the previous acceleration until the next accepted observation.
  void integrate(uint32_t now,int16_t previous){
    if(!tracking)return;
    const uint32_t dt=now-integratedMs;
    if(dt>LIGHTING_ACCEL_MAX_AGE_MS){breakAccel();return;}
    area-=int32_t(previous)*int32_t(dt);
    integratedMs=now;
  }
  void speedSample(uint32_t now,int32_t speed,bool fresh,int16_t accel){
    const uint32_t dt=now-startMs;
    if(started&&dt<200u)return;
    if(started&&dt<=400u){
      if(!fresh)breakAccel();
      integrate(now,accel);
      latest.endMs=now;latest.duration=dt;
      latest.speed=rounded((startSpeed-speed)*10000,36*int32_t(dt));
      latest.paired=tracking;
      if(tracking){
        latest.accel=rounded(area,int32_t(dt));
        ++pairs;
        if(latest.speed>peak.speed)peak=latest;
      }
    }
    started=true;startMs=integratedMs=now;startSpeed=speed;area=0;tracking=fresh;
  }
};
struct LightingDecelState {
  LightingDecelComparison comparison={};
  uint8_t counter=0,accelCounter=0;
  bool hasRaw=false,hasRate=false,latched=false,triggered=false,pending=false;
  bool quiet=false,confirming=false;
  bool gapInWindow=false,coalesced=false;
  uint32_t gapMs=0,accelMs=0,startMs=0;
  int32_t coalescedSpeed=0;
  uint32_t rawMs=0,triggerMs=0,quietMs=0,events=0,rejected=0;
  int32_t rawSpeed=0,decelX10=0;
  int16_t accelX100=0;
  // Diagnostic context only. Never supplies gear for output authorization.
  uint8_t sampleGear=0;
  uint32_t sampleGearMs=0;
  uint8_t diagnosticGear(uint32_t now) const {
    return uint32_t(now-sampleGearMs)<=500u?sampleGear:0u;
  }
  LightingDecelDiagnostics diag={};
};
static inline void lightingDecelReject(LightingDecelState &s,LightingDecelReject reason,uint32_t now,uint16_t speedRaw=UINT16_MAX){
  ++s.rejected;
  ++s.diag.rejectedByReason[uint8_t(reason)];
  s.diag.lastReason=reason;s.diag.lastRejectMs=now;
  const uint8_t gear=s.diagnosticGear(now);
  if(reason==LightingDecelReject::SpeedNegative){
    s.diag.lastNegativeRaw=speedRaw;s.diag.lastNegativeGear=gear;
  }else if(reason==LightingDecelReject::SpeedUnavailable||reason==LightingDecelReject::AccelUnavailable){
    if(reason==LightingDecelReject::SpeedUnavailable){
      if(gear==4u)++s.diag.speedSnaDrive;
      else if(gear)++s.diag.speedSnaNonDrive;
      else ++s.diag.speedSnaUnknown;
    }
    s.diag.lastUnavailableReason=reason;s.diag.lastUnavailableMs=now;
  }else{
    s.diag.lastAbnormalSpeedRaw=speedRaw;s.diag.lastAbnormalGear=gear;
    s.diag.lastAbnormalReason=reason;s.diag.lastAbnormalMs=now;
  }
}
static inline void lightingDecelBreakConfirmation(LightingDecelState &s){
  s.confirming=false;s.pending=false;s.quiet=false;
}
static inline void lightingDecelClearSamples(LightingDecelState &s){
  s.comparison.breakSpeed();
  s.gapInWindow=false;s.coalesced=false;s.hasRaw=false;
  lightingDecelBreakConfirmation(s);
}
static inline bool lightingDecelSpeedFresh(const LightingDecelState &s,uint32_t now){
  return s.hasRaw&&uint32_t(now-s.rawMs)<=200u;
}
static inline bool lightingDecelFresh(const LightingDecelState &s,uint32_t now){
  return lightingDecelSpeedFresh(s,now)&&s.hasRate&&uint32_t(now-s.accelMs)<=LIGHTING_ACCEL_MAX_AGE_MS;
}
// openDBC Tesla DI_speed checksum is byte 0, additive CAN ID and
// payload excluding that byte. Physical Model Y variant acceptance is pending.
static inline uint8_t lightingSpeedChecksumPure(const uint8_t *data){
  uint16_t sum=0x02u+0x57u;
  for(uint8_t i=1;i<8;++i)sum+=data[i];
  return uint8_t(sum);
}
static inline void lightingDecelSpeedPure(LightingDecelState &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,uint8_t window100ms){
  ++s.diag.speedRx;
  uint16_t raw=0;
  const auto invalid=!data||dlc!=8u?LightingDecelReject::SpeedLength:
    data[0]!=lightingSpeedChecksumPure(data)?LightingDecelReject::SpeedChecksum:
    !nagDecodePartySpeedRawPure(data,dlc,raw)?LightingDecelReject::SpeedUnavailable:LightingDecelReject::Count;
  if(invalid!=LightingDecelReject::Count){
    lightingDecelReject(s,invalid,now);lightingDecelClearSamples(s);return;
  }
  const int32_t speed=nagPartySpeedKphX100Pure(raw);
  // DI_vehicleSpeed permits -40..285 km/h. Reverse motion still
  // breaks confirmation and cannot provide a forward speed baseline.
  if(speed<0||speed>28500){
    lightingDecelReject(s,speed<0?LightingDecelReject::SpeedNegative:LightingDecelReject::SpeedRange,now,raw);
    lightingDecelClearSamples(s);return;
  }
  const uint32_t window=uint32_t(window100ms)*100u;
  const uint8_t counter=data[1]&15u;
  if(s.hasRaw){
    const uint32_t dt=now-s.rawMs;
    const uint8_t step=uint8_t((counter+16u-s.counter)&15u);
    if(!step&&speed==(s.coalesced?s.coalescedSpeed:s.rawSpeed)&&dt<=200u){++s.diag.speedDuplicate;return;}
    // A queue drain can timestamp two frames in one millisecond. Track only
    // the second counter for continuity. Never invent elapsed time, refresh
    // freshness, or replace the starting speed.
    if(!dt&&step==1u&&!s.coalesced){
      ++s.diag.speedCoalesced;s.counter=counter;s.coalesced=true;s.coalescedSpeed=speed;return;
    }
    // Allow one missing counter per rolling window, including 15 -> 1.
    // Only measured samples count toward the window; no interpolation.
    if(s.gapInWindow&&uint32_t(now-s.gapMs)>=window)s.gapInWindow=false;
    const bool isolatedGap=step==2u&&!s.gapInWindow;
    const int32_t delta=speed-s.rawSpeed;
    const uint32_t magnitude=uint32_t(delta<0?-delta:delta);
    // A 20 m/s^2 plausibility ceiling, with one quantization step of tolerance.
    if((step!=1u&&!isolatedGap)||!dt||dt>200u||
       uint64_t(magnitude)*1000u>uint64_t(7200u)*dt+8000u){
      const auto reason=dt>200u?LightingDecelReject::SpeedGap:
        (step!=1u&&!isolatedGap)?LightingDecelReject::SpeedCounter:
        !dt?LightingDecelReject::SpeedTimestamp:LightingDecelReject::SpeedPlausibility;
      lightingDecelReject(s,reason,now,raw);lightingDecelClearSamples(s);
    }else if(isolatedGap){
      ++s.diag.speedGapTolerated;s.gapInWindow=true;s.gapMs=now;
    }
  }
  s.coalesced=false;
  s.comparison.speedSample(now,speed,s.hasRate&&uint32_t(now-s.accelMs)<=LIGHTING_ACCEL_MAX_AGE_MS,s.accelX100);
  s.hasRaw=true;s.counter=counter;s.rawMs=now;s.rawSpeed=speed;
}
static inline void lightingDecelAccelPure(LightingDecelState &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,bool enabled,
    uint8_t minKph,uint8_t thresholdX10,uint8_t window100ms,uint8_t cooldownSec){
  ++s.diag.accelRx;
  int16_t accel=0;
  const bool decoded=lightingDecodeDriveAccelPure(data,dlc,accel,&s.sampleGear);
  s.sampleGearMs=now;
  if(!decoded||accel==-2048){
    s.comparison.breakAccel();
    if(!data||dlc!=8u)lightingDecelReject(s,LightingDecelReject::AccelLength,now);
    else if(((data[2]>>5)&7u)!=4u)++s.diag.nonDrive;
    else lightingDecelReject(s,decoded?LightingDecelReject::AccelUnavailable:LightingDecelReject::AccelChecksum,now);
    s.hasRate=false;lightingDecelBreakConfirmation(s);return;
  }
  const uint8_t counter=data[1]&15u;
  if(s.hasRate){
    const uint32_t dt=now-s.accelMs;
    const uint8_t step=uint8_t((counter+16u-s.accelCounter)&15u);
    if(!step&&accel==s.accelX100&&dt<=LIGHTING_ACCEL_MAX_AGE_MS){++s.diag.accelDuplicate;return;}
    if(step!=1u||dt>LIGHTING_ACCEL_MAX_AGE_MS){
      s.comparison.breakAccel();
      lightingDecelReject(s,dt>LIGHTING_ACCEL_MAX_AGE_MS?LightingDecelReject::AccelGap:LightingDecelReject::AccelCounter,now);lightingDecelBreakConfirmation(s);
      if(!step){s.hasRate=false;return;}
    }
  }
  if(!s.comparison.tracking&&s.comparison.started&&s.comparison.startMs==now)
    s.comparison.tracking=true; // first accel may arrive after speed in the same tick
  s.comparison.integrate(now,s.accelX100);
  s.hasRate=true;s.accelMs=now;s.accelCounter=counter;s.accelX100=accel;
  const int32_t decel=-int32_t(accel);
  s.decelX10=decel/10;
  if(!enabled||!lightingDecelSpeedFresh(s,now)){lightingDecelBreakConfirmation(s);return;}
  const uint32_t window=uint32_t(window100ms)*100u;
  if(decel<int32_t(thresholdX10)*5){
    if(!s.quiet){s.quiet=true;s.quietMs=now;}
    if(uint32_t(now-s.quietMs)>=window)s.latched=false;
  }else s.quiet=false;
  if(decel<int32_t(thresholdX10)*10||s.latched){s.confirming=false;return;}
  if(!s.confirming){
    if(s.rawSpeed<int32_t(minKph)*100)return;
    s.confirming=true;s.startMs=now;
  }
  if(uint32_t(now-s.startMs)<window)return;
  s.confirming=false;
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
