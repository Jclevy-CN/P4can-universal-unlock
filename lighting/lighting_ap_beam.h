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
enum class ApBeamButtonPhase : uint8_t { WaitRelease, Ready, Holding, WaitCancelRelease, CancelReady };
enum class ApBeamExit : uint8_t { None, Manual, GateClosed, Reset, Settings };
static constexpr uint32_t AP_BEAM_BUTTON_FRESH_MS=250u;
static constexpr uint32_t AP_BEAM_BUTTON_HOLD_MS=2000u;
static constexpr uint32_t AP_BEAM_CANCEL_RELEASE_MS=60u;
struct ApBeam {
  ApBeamTrain train;
  bool running=false,pressed=false,bodyOwned=false,buttonOwned=false;
  ApBeamButtonPhase buttonPhase=ApBeamButtonPhase::WaitRelease;
  ApBeamExit lastExit=ApBeamExit::None;
  bool buttonSampleSeen=false,buttonReleaseSeen=false,buttonEchoArmed=false;
  uint32_t buttonDownMs=0,buttonSampleMs=0,buttonReleaseMs=0,buttonEchoMs=0;
  uint8_t buttonEchoData[8]={};
  uint32_t buttonUnknown=0,buttonReordered=0,buttonEchoes=0,buttonInterrupted=0;
  uint32_t edge=0,push=0,mirrorMs=0,lampMs=0,attempt=0;
  uint8_t lamp=3;
  bool mirrorLit=false;
  uint8_t echo[6][4]={},head=0;
  uint32_t echoMs[6]={};
  LightingTemplate button;

  void stop(ApBeamExit reason){
    if(running)lastExit=reason;
    running=false;edge=0;train={};
    buttonPhase=ApBeamButtonPhase::WaitRelease;
    buttonSampleSeen=buttonReleaseSeen=false;
  }
  void step(bool allowed,bool rising,uint32_t now){
    if(!allowed){stop(ApBeamExit::GateClosed);return;}
    if(rising&&!apBeamRecent(now,edge,899)){
      edge=now?now:1;running=!running;
      if(!running){train={};lastExit=ApBeamExit::Manual;}
    }
  }
  // A real release precedes activation; after activation two separated
  // release samples are required before a second press can cancel.
  // Codes 1 and 3 are unknown for this gesture, not release evidence.
  void buttonInput(bool allowed,uint8_t raw,uint32_t now){
    if(!allowed){stop(ApBeamExit::GateClosed);pressed=raw==2u;return;}
    if(buttonSampleSeen&&int32_t(now-buttonSampleMs)<0){++buttonReordered;return;}
    const bool gap=buttonSampleSeen&&uint32_t(now-buttonSampleMs)>AP_BEAM_BUTTON_FRESH_MS;
    buttonSampleSeen=true;buttonSampleMs=now;
    if(gap){
      if(buttonPhase==ApBeamButtonPhase::Holding){++buttonInterrupted;buttonPhase=ApBeamButtonPhase::WaitRelease;}
      if(buttonPhase==ApBeamButtonPhase::Ready)buttonPhase=ApBeamButtonPhase::WaitRelease;
      buttonReleaseSeen=false;
    }
    if(raw!=0u&&raw!=2u){
      ++buttonUnknown;
      if(buttonPhase==ApBeamButtonPhase::Holding)++buttonInterrupted;
      if(!running)buttonPhase=ApBeamButtonPhase::WaitRelease;
      buttonReleaseSeen=false;return;
    }
    pressed=raw==2u;
    if(!pressed){
      if(running){
        if(buttonPhase==ApBeamButtonPhase::WaitCancelRelease){
          if(!buttonReleaseSeen){buttonReleaseSeen=true;buttonReleaseMs=now;}
          else if(uint32_t(now-buttonReleaseMs)>=AP_BEAM_CANCEL_RELEASE_MS)
            buttonPhase=ApBeamButtonPhase::CancelReady;
        }
      }else{
        if(buttonPhase==ApBeamButtonPhase::Holding)++buttonInterrupted;
        buttonPhase=ApBeamButtonPhase::Ready;
      }
      return;
    }
    buttonReleaseSeen=false;
    if(buttonPhase==ApBeamButtonPhase::CancelReady&&running){
      // Cancel on the next genuine down sample; no extra long press.
      stop(ApBeamExit::Manual);
      return;
    }
    if(buttonPhase==ApBeamButtonPhase::Ready&&!running){
      buttonPhase=ApBeamButtonPhase::Holding;buttonDownMs=now;
    }
  }
  void buttonTick(bool allowed,uint32_t now){
    if(!allowed){stop(ApBeamExit::GateClosed);return;}
    if(buttonPhase!=ApBeamButtonPhase::Holding)return;
    // RX may have updated the sample after the service clock was read.
    // Neither time regression nor a duplicate can advance a gesture.
    if(int32_t(now-buttonSampleMs)<0)return;
    if(!pressed||uint32_t(now-buttonSampleMs)>AP_BEAM_BUTTON_FRESH_MS){
      ++buttonInterrupted;buttonPhase=ApBeamButtonPhase::WaitRelease;return;
    }
    if(int32_t(now-buttonDownMs)>=int32_t(AP_BEAM_BUTTON_HOLD_MS)){
      running=true;buttonPhase=ApBeamButtonPhase::WaitCancelRelease;
      buttonReleaseSeen=false;
    }
  }
  // Stage the echo before handing the frame to the driver. RX may run
  // on the other core before the send call returns. Consume only one
  // exact match: a real next frame may have identical bytes.
  void stageButtonEcho(const uint8_t *data,uint32_t now){
    memcpy(buttonEchoData,data,8);buttonEchoMs=now;buttonEchoArmed=true;
  }
  bool takeButtonEcho(const uint8_t *data,uint32_t now){
    const int32_t age=int32_t(now-buttonEchoMs);
    if(!buttonEchoArmed||age<0||age>12||memcmp(buttonEchoData,data,8))return false;
    buttonEchoArmed=false;++buttonEchoes;return true;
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
