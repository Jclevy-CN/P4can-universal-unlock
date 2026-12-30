#pragma once
#include "lighting_ambient_pure.h"

// One scheduler for scoped ambient effects. The DBC profile is deliberately
// isolated-bench only. OEM commands are observations, not lamp feedback.
static constexpr uint32_t LIGHTING_ZONE_BASELINE_MS=1500u;
struct LightingZoneBaseline {
  uint8_t frame[7]={},sent[7]={};
  uint32_t ms=0, originalSeq=0;
  bool valid=false;
  LightingAmbientOwner owner=LightingAmbientOwner::None;
};
struct LightingAmbientZoneEngine {
  LightingZoneBaseline zone[6]={};
  uint32_t originalSeq=0, relinquished=0, expired=0;
  bool enabled=false;
  uint8_t cursor=0;
};
struct LightingAmbientIntent {
  LightingAmbientOwner owner=LightingAmbientOwner::None;
  uint8_t zones=0,r=0,g=0,b=0,level=0;
  bool baseColor=false;
};
struct LightingAmbientZonePlan {
  uint8_t frame[7]={},zones=0;
  LightingAmbientOwner owner=LightingAmbientOwner::None;
  uint32_t originalSeq=0;
};
static inline bool lightingZoneFrameValid(const uint8_t *f){
  const uint8_t mode=(f[0]>>1)&3u;
  return (mode==1u||mode==2u)&&(f[4]&127u)<=100u;
}
static inline bool lightingZoneFresh(const LightingZoneBaseline &z,uint32_t now){
  return z.valid&&uint32_t(now-z.ms)<=LIGHTING_ZONE_BASELINE_MS;
}
static inline uint8_t lightingZoneReadyMask(const LightingAmbientZoneEngine &e,uint32_t now){
  uint8_t mask=0;
  for(uint8_t i=0;i<6;i++)if(lightingZoneFresh(e.zone[i],now))mask|=uint8_t(1u<<i);
  return mask;
}
static inline uint8_t lightingZoneOwnerMask(const LightingAmbientZoneEngine &e,LightingAmbientOwner owner){
  uint8_t mask=0;
  for(uint8_t i=0;i<6;i++)if(e.zone[i].owner==owner)mask|=uint8_t(1u<<i);
  return mask;
}
static inline void lightingZoneYield(LightingAmbientZoneEngine &e){
  for(auto &z:e.zone){
    if(z.owner!=LightingAmbientOwner::None)++e.relinquished;
    z.owner=LightingAmbientOwner::None;z.valid=false;
  }
}
static inline void lightingZoneObserve(LightingAmbientZoneEngine &e,const uint8_t *f,uint32_t now){
  ++e.originalSeq;
  const uint8_t mask=lightingAmbientZonesPure(f);
  const bool valid=lightingZoneFrameValid(f);
  if(valid&&mask)e.enabled=true;
  const uint8_t mode=(f[0]>>1)&3u;
  if(mode==0u||mode==3u){lightingZoneYield(e);return;}
  // OFF/SNA with no target is ambiguous; don't use old baseline to override it.
  if(!mask){if(!valid)lightingZoneYield(e);return;}
  for(uint8_t i=0;i<6;i++)if(mask&(1u<<i)){
    auto &z=e.zone[i];
    if(!valid||z.owner!=LightingAmbientOwner::Blind){
      if(z.owner!=LightingAmbientOwner::None)++e.relinquished;
      z.owner=LightingAmbientOwner::None;
    }
    z.valid=valid;z.ms=now;
    z.originalSeq=e.originalSeq;
    memcpy(z.frame,f,7);
    // A normal OEM refresh updates the restore template while the warning
    // remains active. Track the new command as the current presentation so
    // the planner can reapply the warning if the OEM value differs.
    if(valid&&z.owner==LightingAmbientOwner::Blind)memcpy(z.sent,f,7);
  }
}
static inline void lightingZoneExpire(LightingAmbientZoneEngine &e,uint32_t now){
  for(auto &z:e.zone)if(z.valid&&!lightingZoneFresh(z,now)){
    z.valid=false;
    if(z.owner!=LightingAmbientOwner::None){z.owner=LightingAmbientOwner::None;++e.expired;}
  }
}
static inline void lightingZoneSyncPlanFrame(uint8_t *f,const LightingZoneBaseline &z,
    const LightingAmbientIntent *intent,uint8_t mask){
  memcpy(f,z.frame,7);
  lightingAmbientSetZonesPure(f,mask);
  if(intent){
    if(!intent->baseColor){f[1]=intent->r;f[2]=intent->g;f[3]=intent->b;}
    f[4]=uint8_t((f[4]&128u)|(intent->level>100u?100u:intent->level));
    f[0]=uint8_t((f[0]&7u)|8u); // candidate 250ms ramp
  }
}
static inline bool lightingZoneSameValue(const uint8_t *a,const uint8_t *b){
  return !memcmp(a,b,5)&&(a[5]&7u)==(b[5]&7u)&&(a[6]&0xfeu)==(b[6]&0xfeu);
}
// If the newest genuine OEM command already requests the exact same
// presentation, no competing request is needed. This is command agreement,
// not actual lamp feedback or module ownership.
static inline bool lightingZoneOemMatchesIntent(const LightingZoneBaseline &z,
    const LightingAmbientIntent &intent,uint8_t bit,uint32_t now){
  if(intent.owner!=LightingAmbientOwner::Blind||!(intent.zones&bit)||
     z.owner!=LightingAmbientOwner::None||!lightingZoneFresh(z,now))return false;
  uint8_t requested[7];
  lightingZoneSyncPlanFrame(requested,z,&intent,bit);
  return lightingZoneSameValue(requested,z.frame);
}
static inline uint8_t lightingZoneOemMatchingMask(const LightingAmbientZoneEngine &e,
    const LightingAmbientIntent &intent,uint32_t now){
  uint8_t mask=0;
  for(uint8_t i=0;i<6;++i){
    const uint8_t bit=uint8_t(1u<<i);
    if(lightingZoneOemMatchesIntent(e.zone[i],intent,bit,now))mask|=bit;
  }
  return mask;
}
static inline const LightingAmbientIntent *lightingZoneIntent(const LightingAmbientIntent (&intents)[2],uint8_t bit){
  for(const auto &i:intents)if(i.owner!=LightingAmbientOwner::None&&(i.zones&bit))return &i;
  return nullptr;
}
// Intents are highest priority first: warning, turn. Valid OEM refreshes
// update the blind restore template; OFF/invalid and expiry still yield.
// Only one compatible color/metadata group can be prepared per OEM frame.
static inline LightingAmbientZonePlan lightingZonePlan(LightingAmbientZoneEngine &e,
    const LightingAmbientIntent (&intents)[2],uint32_t now,uint8_t deferRelease=0){
  lightingZoneExpire(e,now);
  LightingAmbientZonePlan p{};p.originalSeq=e.originalSeq;
  auto append=[&](uint8_t i,const LightingAmbientIntent *wanted){
    auto &z=e.zone[i];const uint8_t bit=uint8_t(1u<<i);
    if(!lightingZoneFresh(z,now))return;
    if((deferRelease&bit)&&z.owner==LightingAmbientOwner::Blind&&
       (!wanted||wanted->owner!=LightingAmbientOwner::Blind))return;
    if(wanted&&lightingZoneOemMatchesIntent(z,*wanted,bit,now))return;
    uint8_t frame[7];lightingZoneSyncPlanFrame(frame,z,wanted,bit);
    const auto owner=wanted?wanted->owner:LightingAmbientOwner::None;
    if(z.owner==owner&&(owner==LightingAmbientOwner::None||lightingZoneSameValue(frame,z.sent)))return;
    if(!p.zones){memcpy(p.frame,frame,7);p.owner=owner;}
    else if(p.owner!=owner||!lightingZoneSameValue(p.frame,frame))return;
    p.zones|=bit;lightingAmbientSetZonesPure(p.frame,p.zones);
  };
  // The caller selects the scope. append() independently checks each baseline.
  // Start new warnings first; then release ended effects before reapplying
  // an existing warning, preventing full-cabin refreshes from starving a
  // pending restore indefinitely.
  if(intents[0].owner==LightingAmbientOwner::Blind){
    for(uint8_t n=0;n<6;++n){
      const uint8_t i=(e.cursor+n)%6u;
      if((intents[0].zones&(1u<<i))&&e.zone[i].owner!=LightingAmbientOwner::Blind)append(i,&intents[0]);
    }
    if(p.zones){
      for(uint8_t n=0;n<6;++n){
        const uint8_t i=(e.cursor+n)%6u;
        if((intents[0].zones&(1u<<i))&&e.zone[i].owner==LightingAmbientOwner::Blind)append(i,&intents[0]);
      }
      return p;
    }
  }
  for(uint8_t n=0;n<6;n++){const uint8_t i=(e.cursor+n)%6u; if(!lightingZoneIntent(intents,1u<<i))append(i,nullptr);}
  if(p.zones)return p;
  if(intents[0].owner==LightingAmbientOwner::Blind){
    for(uint8_t n=0;n<6;++n){
      const uint8_t i=(e.cursor+n)%6u;
      if(intents[0].zones&(1u<<i))append(i,&intents[0]);
    }
    if(p.zones)return p;
  }
  for(uint8_t j=1;j<2;j++){
    for(uint8_t n=0;n<6;n++){const uint8_t i=(e.cursor+n)%6u; if(lightingZoneIntent(intents,1u<<i)==&intents[j])append(i,&intents[j]);}
    if(p.zones)return p;
  }
  return p;
}
static inline bool lightingZoneAccept(LightingAmbientZoneEngine &e,const LightingAmbientZonePlan &p){
  bool complete=true;
  for(uint8_t i=0;i<6;i++)if(p.zones&(1u<<i)){
    auto &z=e.zone[i];
    if(!z.valid||int32_t(z.originalSeq-p.originalSeq)>0){
      complete=false;
      continue;
    }
    z.owner=p.owner;
    memcpy(z.sent,p.frame,7);
  }
  if(!complete)return false;
  // Round-robin within equal priority when OEM metadata makes groups
  // incompatible; never rotate a lower-priority effect ahead of a warning.
  const uint8_t old=e.cursor;
  for(uint8_t n=0;n<6;n++){
    const uint8_t i=(old+n)%6u;
    if(p.zones&(1u<<i)){e.cursor=(i+1u)%6u;break;}
  }
  return true;
}
