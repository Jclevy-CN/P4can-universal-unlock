#pragma once
#include <stdint.h>

// Native handoff, not a switch replay: only a fresh physical press followed
// by a fresh OEM LATCHED report can enter running. Never generate a lamp or
// switch command from this state. A native OFF/FAULT/unknown or transport/AP
// loss must end the session; a new idle-to-press sequence is then required.
struct LightingApButtonPure {
  bool idleSeen=false, held=false, candidate=false, running=false;
  uint32_t sampleMs=0, pressMs=0, releaseMs=0;
};
static constexpr uint32_t LIGHTING_AP_BUTTON_FRESH_MS=350u;
static constexpr uint32_t LIGHTING_AP_BUTTON_CONFIRM_MS=1000u;
static constexpr uint32_t LIGHTING_AP_BUTTON_MIN_HOLD_MS=2500u;
static constexpr uint32_t LIGHTING_AP_BUTTON_MAX_HOLD_MS=8000u;

static inline bool lightingApButtonAge(uint32_t now,uint32_t stamp,uint32_t limit){
  return stamp!=0u && uint32_t(now-stamp)<=limit;
}
static inline void lightingApButtonObserve(LightingApButtonPure &s,bool authorized,
                                           bool pressed,uint32_t now){
  if(!authorized){s={};return;}
  if(!lightingApButtonAge(now,s.sampleMs,LIGHTING_AP_BUTTON_FRESH_MS))s={};
  const bool edge=pressed&&!s.held;
  const bool release=!pressed&&s.held;
  s.sampleMs=now;
  s.held=pressed;
  if(edge&&s.idleSeen){
    s.idleSeen=false;
    if(s.running){s.running=false;s.candidate=false;s.pressMs=0;}
    else {s.candidate=true;s.pressMs=now;s.releaseMs=0;}
  }
  if(release&&s.candidate){
    if(uint32_t(now-s.pressMs)<LIGHTING_AP_BUTTON_MIN_HOLD_MS)s.candidate=false;
    else s.releaseMs=now;
  }
  if(!pressed)s.idleSeen=true;
}
static inline void lightingApButtonTick(LightingApButtonPure &s,bool authorized,
                                       bool feedbackFresh,bool nativeLatched,
                                       bool feedbackVeto,uint32_t feedbackMs,uint32_t now){
  if(!authorized||!lightingApButtonAge(now,s.sampleMs,LIGHTING_AP_BUTTON_FRESH_MS)){
    s={};return;
  }
  if(s.running&&(!feedbackFresh||!nativeLatched||feedbackVeto)){
    s.running=false;s.candidate=false;s.idleSeen=false;s.pressMs=0;
  }
  if(!s.candidate)return;
  if(feedbackVeto||uint32_t(now-s.pressMs)>LIGHTING_AP_BUTTON_MAX_HOLD_MS||
     (s.releaseMs&&uint32_t(now-s.releaseMs)>LIGHTING_AP_BUTTON_CONFIRM_MS)){
    s.candidate=false;return;
  }
  if(uint32_t(now-s.pressMs)>=LIGHTING_AP_BUTTON_MIN_HOLD_MS&&
     feedbackFresh&&nativeLatched&&int32_t(feedbackMs-s.pressMs)>0){
    s.running=true;s.candidate=false;
  }
}

// Explicit engineering-build input adapter. The physical button toggles the
// request; it never manufactures a button edge. An interrupted interval
// requires a new released -> pressed sequence. No persisted running state.
struct LightingApButtonCoursePure {
  bool idleSeen=false, held=false, running=false;
  uint32_t sampleMs=0, startedMs=0;
};
static constexpr uint32_t LIGHTING_AP_COURSE_RUN_MS=5000u;
static inline bool lightingApButtonCourseActive(const LightingApButtonCoursePure &s,
                                                 bool eligible,uint32_t now){
  return eligible && s.running &&
    lightingApButtonAge(now,s.sampleMs,LIGHTING_AP_BUTTON_FRESH_MS) &&
    uint32_t(now-s.startedMs)<LIGHTING_AP_COURSE_RUN_MS;
}
static inline void lightingApButtonCourseTick(LightingApButtonCoursePure &s,
                                               bool eligible,uint32_t now){
  if(!eligible||!lightingApButtonAge(now,s.sampleMs,LIGHTING_AP_BUTTON_FRESH_MS)||
     (s.running&&uint32_t(now-s.startedMs)>=LIGHTING_AP_COURSE_RUN_MS))s={};
}
static inline void lightingApButtonCourseObserve(LightingApButtonCoursePure &s,
                                                  bool eligible,bool pressed,uint32_t now){
  lightingApButtonCourseTick(s,eligible,now);
  if(!eligible)return;
  const bool edge=pressed&&!s.held;
  s.sampleMs=now;
  s.held=pressed;
  if(edge&&s.idleSeen){
    s.idleSeen=false;
    s.running=!s.running;
    s.startedMs=s.running?now:0u;
  }
  if(!pressed)s.idleSeen=true;
}
