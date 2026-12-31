#pragma once
#include <stdint.h>
#include <string.h>

// Behavior reference: AmenYang/P4-CAN-Universal-v3.35.3 af246015, AP1 retry.
// RX and service timestamps can be sampled in the opposite order on two cores.
static inline bool apBeamRecent(uint32_t now,uint32_t stamp,int32_t limit){
  return stamp && int32_t(now-stamp)<=limit;
}
struct ApBeamTrain {
  uint32_t started=0;
  uint8_t left=0, attempts=0;
  bool spent=false;

  bool due(uint32_t now,bool fresh,bool lit,uint32_t driverPush){
    if(left)return true; // Complete a started group, even after a lit report.
    if(!fresh)return false;
    if(lit){*this={};return false;}
    if(spent){
      if(apBeamRecent(now,started,1199))return false;
      *this={};
    }
    if(apBeamRecent(now,driverPush,119))return false;
    if(attempts&&apBeamRecent(now,started,299))return false;
    if(attempts>=20){spent=true;return false;}
    started=now?now:1; ++attempts; left=4;
    return true;
  }
};
struct ApBeam {
  ApBeamTrain train;
  bool running=false,pressed=false,bodyOwned=false,buttonOwned=false;
  bool buttonReady=false,buttonPending=false,buttonEchoUsed=false;
  uint32_t buttonDownMs=0,buttonSampleMs=0;
  // Read-only gesture diagnostics. Values are observations, not lamp feedback.
  uint32_t buttonRx=0,buttonLastHoldMs=0,buttonGapRejects=0,buttonClockSkips=0;
  uint8_t buttonRaw=0,buttonRawSeen=0,buttonGestureResult=0;
  // Result: 1 press needs release, 2 sample gap, 3 early release,
  // 4 AP inactive, 5 recognized, 6 cancelled by tap.
  void buttonObserveRaw(uint8_t raw){
    buttonRaw=raw&3u;buttonRawSeen|=uint8_t(1u<<buttonRaw);++buttonRx;
  }
  uint32_t edge=0,push=0,mirrorMs=0,lampMs=0,attempt=0;
  uint8_t lamp=3;
  bool mirrorLit=false;
  uint8_t echo[6][4]={},head=0;
  uint32_t echoMs[6]={};
  LightingTemplate button;

  void step(bool allowed,bool rising,uint32_t now){
    if(!allowed){
      if(buttonPending){buttonGestureResult=4;buttonLastHoldMs=int32_t(now-buttonDownMs)>=0?uint32_t(now-buttonDownMs):0u;}
      running=false;edge=0;train={};buttonReady=false;buttonPending=false;return;
    }
    if(rising&&!apBeamRecent(now,edge,899)){
      edge=now?now:1;running=!running;
      if(!running)train={};
    }
  }
  // Button-only gesture: a fresh release must precede each deliberate press.
  // Tick cannot turn a stale, missing or synthetic press into a long hold.
  void buttonInput(bool allowed,bool down,uint32_t now){
    if(!allowed){step(false,false,now);pressed=down;return;}
    // RX and service may process timestamps in a different order. Never
    // refresh or cancel a pending gesture with an older captured sample.
    if(buttonSampleMs&&int32_t(now-buttonSampleMs)<0){++buttonClockSkips;return;}
    if(!down){
      if(buttonPending){buttonLastHoldMs=uint32_t(now-buttonDownMs);buttonGestureResult=3;}
      pressed=false;buttonReady=true;buttonPending=false;buttonSampleMs=now;return;
    }
    if(pressed&&buttonPending&&uint32_t(now-buttonSampleMs)>250u){
      buttonLastHoldMs=uint32_t(buttonSampleMs-buttonDownMs);
      buttonPending=false;buttonReady=false;buttonGestureResult=2;++buttonGapRejects;
    }
    if(!pressed&&buttonReady){
      buttonReady=false;
      if(running){running=false;train={};buttonPending=false;buttonGestureResult=6;}
      else{buttonPending=true;buttonDownMs=now;buttonLastHoldMs=0;buttonGestureResult=0;}
    }else if(!pressed&&!buttonReady)buttonGestureResult=1;
    pressed=true;buttonSampleMs=now;
  }
  void buttonTick(bool allowed,uint32_t now){
    if(!allowed){step(false,false,now);return;}
    if(!buttonPending)return;
    // Do not interpret a newer RX timestamp as an unsigned timeout, and
    // do not activate from an older service clock. Wait for the next tick.
    if(int32_t(now-buttonSampleMs)<0||int32_t(now-buttonDownMs)<0){++buttonClockSkips;return;}
    if(!pressed||uint32_t(now-buttonSampleMs)>250u){
      buttonLastHoldMs=uint32_t(buttonSampleMs-buttonDownMs);
      buttonPending=false;buttonReady=false;buttonGestureResult=2;++buttonGapRejects;return;
    }
    if(uint32_t(now-buttonDownMs)>=2000u){
      running=true;buttonPending=false;buttonLastHoldMs=uint32_t(now-buttonDownMs);buttonGestureResult=5;
    }
  }
  bool report(uint32_t now,bool &lit)const{
    const bool direct=lamp!=3&&apBeamRecent(now,lampMs,600);
    const bool mirror=apBeamRecent(now,mirrorMs,600);
    lit=direct&&(!mirror||int32_t(lampMs-mirrorMs)>0)?lamp!=0:mirror&&mirrorLit;
    return direct||mirror;
  }
  bool echoed(const uint8_t *data,uint32_t now)const{
    for(unsigned i=0;i<6;i++)
      if(apBeamRecent(now,echoMs[i],699)&&!memcmp(echo[i],data,4))return true;
    return false;
  }
  void record(const uint8_t *data,uint32_t now){
    memcpy(echo[head],data,4);echoMs[head]=now?now:1;head=(head+1)%6;
    if(train.left)--train.left;
  }
};
static inline void apBeamBody(uint8_t *data,bool on){
  data[1]=uint8_t((data[1]&~0x18u)|(on?0x10u:0u));
  data[3]&=0xfeu;
  if(on&&!(data[0]&3u))data[0]|=1u;
}
