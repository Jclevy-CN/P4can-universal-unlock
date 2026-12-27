#pragma once
#include <stdint.h>

// Input normalization only. Run and retry policy use the 4.10 state machines.
struct LightingApInputPure {
  bool idleSeen=false, held=false;
  uint32_t sampleMs=0;
};
static constexpr uint32_t LIGHTING_AP_BUTTON_FRESH_MS=350u;
static inline bool lightingApButtonAge(uint32_t now,uint32_t stamp,uint32_t limit){
  return stamp!=0u&&uint32_t(now-stamp)<=limit;
}
static inline bool lightingApInputButtonEdge(LightingApInputPure &s,bool authorized,
                                              bool pressed,uint32_t now){
  if(!authorized){s={};return false;}
  if(!lightingApButtonAge(now,s.sampleMs,LIGHTING_AP_BUTTON_FRESH_MS))s={};
  const bool edge=pressed&&!s.held&&s.idleSeen;
  s.sampleMs=now;s.held=pressed;
  if(edge)s.idleSeen=false;
  if(!pressed)s.idleSeen=true;
  return edge;
}
