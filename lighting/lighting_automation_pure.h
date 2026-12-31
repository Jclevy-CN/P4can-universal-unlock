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

// Explicit per-side warning state; no lamp ownership or output dependency.
// IDs 0..5 also match the existing per-side diagnostic state codes.
enum class LightingBlindState : uint8_t {
  Idle=0, Active=1, SignalHold=2, ClearPending=3, Cleared=4, Expired=5
};
static constexpr uint32_t LIGHTING_BLIND_FRESH_MS=500u;
struct LightingBlindSide {
  LightingBlindState state=LightingBlindState::Idle;
  uint32_t lastWarningMs=0, lastClearMs=0, clearSince=0;
  uint8_t clearCount=0;
};
struct LightingBlindDecision {
  LightingBlindState state=LightingBlindState::Idle;
  bool live=false, hold=false; // hold permission never grants new ownership
  uint32_t ageMs=0;
  uint8_t restoreReason=0; // 1 confirmed clear, 2 signal expired
};
// Project time-driven transitions without needing a new CAN frame. All
// consumers (planner, send recheck and diagnostics) use this same decision.
static inline LightingBlindDecision lightingBlindDecisionPure(
    const LightingBlindSide &s,uint32_t now,uint32_t holdMs){
  LightingBlindDecision d{};
  d.state=s.state;
  if(s.state==LightingBlindState::Idle)return d;
  d.ageMs=uint32_t(now-s.lastWarningMs);
  if(s.state==LightingBlindState::Cleared){d.restoreReason=1;return d;}
  if(s.state==LightingBlindState::Expired){d.restoreReason=2;return d;}
  // Live acquisition retains the previous fresh, confirmed warning gate.
  d.live=s.state==LightingBlindState::Active&&s.lastWarningMs!=0u&&
    d.ageMs<=LIGHTING_BLIND_FRESH_MS;
  d.hold=d.ageMs<=holdMs;
  if(d.live)return d;
  if(!d.hold){d.state=LightingBlindState::Expired;d.restoreReason=2;return d;}
  if(s.state!=LightingBlindState::ClearPending||
     uint32_t(now-s.lastClearMs)>LIGHTING_BLIND_FRESH_MS)
    d.state=LightingBlindState::SignalHold;
  return d;
}
static inline void lightingBlindSideTickPure(LightingBlindSide &s,uint32_t now,uint32_t holdMs){
  s.state=lightingBlindDecisionPure(s,now,holdMs).state;
  if(s.state!=LightingBlindState::ClearPending)s.clearCount=0;
}
enum class LightingBlindEvidence : uint8_t { Warning, Clear, Unknown };
static inline void lightingBlindSideStepPure(LightingBlindSide &s,
    LightingBlindEvidence evidence,uint32_t now,uint32_t clearMs,uint32_t holdMs){
  // Materialize elapsed transitions before consuming new evidence. Unknown
  // input or a duplicate cannot renew the last confirmed warning deadline.
  lightingBlindSideTickPure(s,now,holdMs);
  if(evidence==LightingBlindEvidence::Warning){
    s.state=LightingBlindState::Active;s.lastWarningMs=now;s.clearCount=0;return;
  }
  if(s.state==LightingBlindState::Idle||s.state==LightingBlindState::Cleared||
     s.state==LightingBlindState::Expired)return;
  if(evidence==LightingBlindEvidence::Clear){
    if(s.state!=LightingBlindState::ClearPending||!s.clearCount)s.clearSince=now;
    s.state=LightingBlindState::ClearPending;s.lastClearMs=now;
    if(s.clearCount<255u)++s.clearCount;
    if(s.clearCount>=3u&&uint32_t(now-s.clearSince)>=clearMs){
      s.state=LightingBlindState::Cleared;s.clearCount=0;
    }
  }else{
    s.state=LightingBlindState::SignalHold;s.clearCount=0;
  }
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
  LightingBlindSide sides[2]={};
  uint8_t lastFault=0; // 1 length, 2 checksum, 3 counter, 4 unavailable
  uint32_t lastFaultMs=0;
};
static inline void lightingBlindObservePure(LightingBlindObservation &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,uint32_t clearMs,uint32_t holdMs){
  ++s.frames;
  if(!data||dlc!=8u){
    ++s.rejected;s.lastFault=1;s.lastFaultMs=now;s.streak=0;s.checksumOk=false;
    for(auto &side:s.sides)lightingBlindSideStepPure(side,LightingBlindEvidence::Unknown,now,clearMs,holdMs);
    return;
  }
  const uint8_t left=(data[0]>>4)&3u,right=(data[0]>>6)&3u,counter=data[6]>>4;
  const bool checksum=teslaAdditiveChecksumPure(0x39bu,data)==data[7];
  if(checksum&&s.seen&&s.checksumOk&&counter==s.counter&&
     left==s.left&&right==s.right&&uint32_t(now-s.ms)<=LIGHTING_BLIND_FRESH_MS)return; // duplicate, not freshness
  const bool consecutive=checksum&&s.seen&&s.checksumOk&&
    uint32_t(now-s.ms)<=LIGHTING_BLIND_FRESH_MS&&counter==((s.counter+1u)&15u);
  // Allow one missing counter only while the same confirmed warning persists.
  // Require two normal steps before rearming. Never extrapolate a stale value.
  const bool jump=checksum&&s.seen&&s.checksumOk&&counter!=((s.counter+1u)&15u);
  if(jump)++s.jumps;
  if(!checksum||jump||left==3u||right==3u){
    s.lastFault=!checksum?2u:jump?3u:4u;s.lastFaultMs=now;
  }
  const bool bridge=jump&&!s.gapRecovery&&s.streak>=3u&&counter==((s.counter+2u)&15u)&&
    uint32_t(now-s.ms)<=LIGHTING_BLIND_FRESH_MS&&left==s.left&&right==s.right&&
    (left==1u||left==2u||right==1u||right==2u);
  if(bridge){++s.tolerated;s.gapRecovery=2;}
  else if(!consecutive)s.gapRecovery=0;
  else if(s.gapRecovery)--s.gapRecovery;
  s.streak=bridge?3u:checksum?(consecutive?(s.streak<3u?s.streak+1u:3u):1u):0u;
  if(!checksum)++s.rejected;
  for(unsigned i=0;i<2;++i){
    const uint8_t value=i?right:left;
    const auto evidence=checksum&&s.streak>=3u&&(value==1u||value==2u)?LightingBlindEvidence::Warning:
      checksum&&consecutive&&value==0u?LightingBlindEvidence::Clear:LightingBlindEvidence::Unknown;
    lightingBlindSideStepPure(s.sides[i],evidence,now,clearMs,holdMs);
  }
  s.seen=true;s.checksumOk=checksum;s.ms=now;s.left=left;s.right=right;s.counter=counter;
}
static inline bool lightingBlindFreshPure(const LightingBlindObservation &s,uint32_t now){
  return s.seen&&s.checksumOk&&s.streak>=3u&&uint32_t(now-s.ms)<=LIGHTING_BLIND_FRESH_MS&&
    (s.left!=3u||s.right!=3u);
}
static inline bool lightingBlindWarningPure(const LightingBlindObservation &s,uint32_t now){
  return lightingBlindFreshPure(s,now)&&(s.left==1u||s.left==2u||s.right==1u||s.right==2u);
}

// Automatic fog uses only validated CHASSIS acceleration in D gear.
static constexpr uint32_t LIGHTING_ACCEL_MAX_AGE_MS=50u;
enum class LightingDecelReject : uint8_t { AccelLength, AccelChecksum, AccelUnavailable, AccelCounter, AccelGap, Count };
static constexpr uint8_t LIGHTING_DECEL_REASON_COUNT=uint8_t(LightingDecelReject::Count);
static inline const char *lightingDecelReasonName(LightingDecelReject reason){
  static constexpr const char *names[]={"accelLength","accelChecksum","accelUnavailable","accelCounter","accelGap"};
  const uint8_t i=uint8_t(reason);
  return i<LIGHTING_DECEL_REASON_COUNT?names[i]:"none";
}
struct LightingDecelDiagnostics {
  uint32_t accelRx=0,nonDrive=0,accelDuplicate=0;
  uint32_t rejectedByReason[LIGHTING_DECEL_REASON_COUNT]={};
  LightingDecelReject lastReason=LightingDecelReject::Count;
  LightingDecelReject lastAbnormalReason=LightingDecelReject::Count;
  LightingDecelReject lastUnavailableReason=LightingDecelReject::Count;
  uint32_t lastRejectMs=0,lastAbnormalMs=0,lastUnavailableMs=0;
  uint32_t unavailable()const{return rejectedByReason[uint8_t(LightingDecelReject::AccelUnavailable)];}
  uint32_t abnormal()const{uint32_t n=0;for(uint8_t i=0;i<LIGHTING_DECEL_REASON_COUNT;++i)if(i!=uint8_t(LightingDecelReject::AccelUnavailable))n+=rejectedByReason[i];return n;}
};
struct LightingDecelState {
  uint8_t accelCounter=0;
  bool hasRate=false,latched=false,triggered=false,pending=false,quiet=false,confirming=false;
  uint32_t accelMs=0,startMs=0,triggerMs=0,quietMs=0,events=0,rejected=0;
  int32_t decelX10=0;
  int16_t accelX100=0;
  LightingDecelDiagnostics diag={};
};
static inline void lightingDecelReject(LightingDecelState &s,LightingDecelReject reason,uint32_t now){
  ++s.rejected;++s.diag.rejectedByReason[uint8_t(reason)];
  s.diag.lastReason=reason;s.diag.lastRejectMs=now;
  if(reason==LightingDecelReject::AccelUnavailable){s.diag.lastUnavailableReason=reason;s.diag.lastUnavailableMs=now;}
  else{s.diag.lastAbnormalReason=reason;s.diag.lastAbnormalMs=now;}
}
static inline void lightingDecelBreakConfirmation(LightingDecelState &s){s.confirming=false;s.pending=false;s.quiet=false;}
static inline bool lightingDecelFresh(const LightingDecelState &s,uint32_t now){
  return s.hasRate&&uint32_t(now-s.accelMs)<=LIGHTING_ACCEL_MAX_AGE_MS;
}
static inline void lightingDecelAccelPure(LightingDecelState &s,
    const uint8_t *data,uint8_t dlc,uint32_t now,bool enabled,
    uint8_t thresholdX10,uint8_t window100ms,uint8_t cooldownSec){
  ++s.diag.accelRx;
  int16_t accel=0;
  const bool decoded=lightingDecodeDriveAccelPure(data,dlc,accel);
  if(!decoded||accel==-2048){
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
      lightingDecelReject(s,dt>LIGHTING_ACCEL_MAX_AGE_MS?LightingDecelReject::AccelGap:LightingDecelReject::AccelCounter,now);
      lightingDecelBreakConfirmation(s);if(!step){s.hasRate=false;return;}
    }
  }
  s.hasRate=true;s.accelMs=now;s.accelCounter=counter;s.accelX100=accel;
  const int32_t decel=-int32_t(accel);s.decelX10=decel/10;
  if(!enabled){lightingDecelBreakConfirmation(s);return;}
  const uint32_t window=uint32_t(window100ms)*100u;
  if(decel<int32_t(thresholdX10)*5){
    if(!s.quiet){s.quiet=true;s.quietMs=now;}
    if(uint32_t(now-s.quietMs)>=window)s.latched=false;
  }else s.quiet=false;
  if(decel<int32_t(thresholdX10)*10||s.latched){s.confirming=false;return;}
  if(!s.confirming){s.confirming=true;s.startMs=now;}
  if(uint32_t(now-s.startMs)<window)return;
  s.confirming=false;s.latched=true;
  if(s.triggered&&uint32_t(now-s.triggerMs)<uint32_t(cooldownSec)*1000u)return;
  s.triggered=true;s.triggerMs=now;s.pending=true;++s.events;
}
static inline bool lightingDecelConsume(LightingDecelState &s,uint32_t now){
  const bool event=s.pending&&lightingDecelFresh(s,now)&&uint32_t(now-s.triggerMs)<=100u;
  s.pending=false;return event;
}
