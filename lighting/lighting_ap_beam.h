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
  uint32_t edge=0,push=0,mirrorMs=0,lampMs=0,attempt=0;
  uint8_t lamp=3;
  bool mirrorLit=false;
  uint8_t echo[6][4]={},head=0;
  uint32_t echoMs[6]={};
  LightingTemplate button;

  void step(bool allowed,bool rising,uint32_t now){
    if(!allowed){running=false;edge=0;train={};buttonReady=false;buttonPending=false;return;}
    if(rising&&!apBeamRecent(now,edge,899)){
      edge=now?now:1;running=!running;
      if(!running)train={};
    }
  }
  // Button-only gesture: a fresh release must precede each deliberate press.
  // Tick cannot turn a stale, missing or synthetic press into a long hold.
  void buttonInput(bool allowed,bool down,uint32_t now){
    if(!allowed){step(false,false,now);pressed=down;return;}
    if(!down){pressed=false;buttonReady=true;buttonPending=false;buttonSampleMs=now;return;}
    if(pressed&&buttonPending&&uint32_t(now-buttonSampleMs)>250u){
      buttonPending=false;buttonReady=false;
    }
    if(!pressed&&buttonReady){
      buttonReady=false;
      if(running){running=false;train={};buttonPending=false;}
      else{buttonPending=true;buttonDownMs=now;}
    }
    pressed=true;buttonSampleMs=now;
  }
  void buttonTick(bool allowed,uint32_t now){
    if(!allowed){step(false,false,now);return;}
    if(buttonPending&&(!pressed||uint32_t(now-buttonSampleMs)>250u)){
      buttonPending=false;buttonReady=false;
    }
    if(buttonPending&&uint32_t(now-buttonDownMs)>=2000u){
      running=true;buttonPending=false;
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
