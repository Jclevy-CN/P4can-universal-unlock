#pragma once
#include <stdint.h>

// Software admission shared by door hazard (MUX0) and button strobe (MUX1).
// Call only with the global TX barrier held. This is not bus arbitration or
// physical TX confirmation. Never combine two distinct MUX payloads.
struct BodySwitchArbiter {
  uint32_t epoch=0, lastAttemptMs=0, doorLeaseMs=0;
  bool attempted=false, doorLease=false;
};
static BodySwitchArbiter bodySwitchArbiter;
static inline bool bodySwitchAdmit(BodySwitchArbiter &s,uint32_t epoch,uint32_t now,
                                  uint8_t mux,bool doorPress,uint8_t actualMux){
  if(!epoch||mux>1u||mux!=actualMux)return false;
  if(s.epoch!=epoch){s={};s.epoch=epoch;}
  // Reserve the short press/release transaction across both MUX streams.
  // A lost owner cannot starve the other stream forever.
  if(s.doorLease&&uint32_t(now-s.doorLeaseMs)>1000u)s.doorLease=false;
  if(mux==0u&&doorPress){s.doorLease=true;s.doorLeaseMs=now;}
  if(mux==1u&&s.doorLease)return false;
  if(s.attempted&&uint32_t(now-s.lastAttemptMs)<5u)return false;
  s.attempted=true;s.lastAttemptMs=now;
  return true;
}
static inline void bodySwitchDoorResult(BodySwitchArbiter &s,bool press,bool accepted){
  if(!press&&accepted)s.doorLease=false;
}
static inline void bodySwitchDoorCancel(BodySwitchArbiter &s){s.doorLease=false;}
