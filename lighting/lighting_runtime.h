#pragma once
#include "../config_transaction.h"
#include "lighting_reference_pure.h"
#include "lighting_ap_button_pure.h"
#include "lighting_brake_state_pure.h"
#include "body_switch_arbiter.h"
#include "lighting_ambient_pure.h"
#include "lighting_ambient_engine_pure.h"
#include "lighting_automation_pure.h"
#include "../auto_blinker_pure.h"
#include "../tesla_can_fields_pure.h"

// All lighting output uses physical BODY and the shared TX barrier.
struct LightingTemplate {
  bool valid=false, sent=false;
  uint32_t ms=0, sentMs=0;
  uint8_t data[8]={}, last[8]={}, counter=0;
};
#include "lighting_strobe.h"
struct LightingRuntime {
  LightingStrobeRuntime strobe;
  uint32_t epoch=0;
  LightingTemplate stalk, body;
  LightingAp1RunPure run={};
  LightingApInputPure apInput={};
  uint8_t apInputKind=0xffu;
  LightingAp1PushPure train={};
  LightingBrakeSample brake[2]={};
  LightingBrakeDecision brakeDecision={};
  LightingBrakeContext brakeContext={};
  uint8_t prevPush=0, beam5=0, beamD4=0, beam6=3, beam6Right=3;
  uint32_t carPushMs=0, beam5Ms=0, beam6Ms=0;
  // AP 强制远光在线诊断，字段名与 Lx 固件 /api/lighting 对齐：
  // 实车不亮时不再靠猜，直接看断在 AP 门控 / 0x3E9 写入 / 拨杆边沿 / 补发哪一环。
  uint32_t ap3e9TxOk=0;       // 0x3E9 决策帧成功发出次数（Lx: ap3e9TxOk）
  uint32_t hbEdgeCount=0;     // 识别到的远光拨杆 PUSH 边沿数（Lx: hbEdge）
  uint32_t rearmCount=0;      // 因拨杆边沿重新武装的次数（Lx: rearmActive 上升沿）
  uint32_t rearmFailCount=0;  // 一轮补发配额用尽的次数（Lx: rearmTimeout）
  uint32_t lastHbEdgeMs=0;
  bool beamLitNow=false;      // 最近一次 0x3F5/0x3F6 报的灯态（Lx: beamLit）
  bool dynSent=false;
  uint32_t lastBodyAttempt=0, lastStalkAttempt=0;
  // 转向灯氛围闪烁：车机 0x679 模板 + 两组灯相位 + 上一帧回显去重。
  bool ambCarValid=false;
  uint32_t ambCarMs=0;
  uint8_t ambCar[7]={};
  LightingAmbientPhasePure ambPhase2={}, ambPhase3={};
  bool ambLastValid=false, ambPreparedValid=false;
  uint8_t ambPrepared[7]={};
  // ambLastMs records successful enqueues. Failed attempts can still be rate limited.
  uint32_t ambLastMs=0, ambPaceMs=0;
  enum class FollowSlot : uint8_t { Open, RetryBlind, Closed };
  FollowSlot ambFollowSlot=FollowSlot::Closed;
  uint8_t ambLast[7]={};
  // 上一帧我们的颜色：交替时两色都在 600 ms 回显窗内，只比最后一帧会误判。
  bool ambPrevValid=false;
  uint8_t ambPrev[7]={};
  // 车机推了新 0x679：下一 tick 立即回发，不必等 20 ms 保活间隔。
  bool ambCarPending=false;
  // 上一次已响应的车机 0x679 内容签名（d1-d6）。音潮律动会持续推相同内容的帧，
  // 只有内容真正变化才算新事件，否则每帧都置 pending 会退化成 10 ms 泛洪。
  uint8_t ambCarSig[6]={};
  bool ambCarSigValid=false;
  LightingAmbientOwner ambOwner=LightingAmbientOwner::None, ambAppliedOwner=LightingAmbientOwner::None;
  bool ambReleasePrepared=false, ambApplied=false;
  uint8_t ambBlindAppliedZones=0;
  bool ambScopedActive=false, ambScopedPrepared=false;
  LightingAmbientZoneEngine ambZones={};
  LightingAmbientZonePlan ambZonePlan={};
  bool ambOverride=false;          // 正在接管：模板冻结，整段只发选中的那一种颜色
  uint8_t ambFrozen[7]={};         // 接管瞬间的车机模板：帧结构与亮度上限都基于它
  uint8_t ambRestore[7]={};        // 最近一次车机原色，退出时还一帧交还控制权
  bool ambRestoreValid=false;
  // Latest genuine OEM frame after echo filtering.
  uint32_t ambRxAnyMs=0;
  // 最近两次「车机真帧」之间的间隔。音潮律动 / 播放音乐时 GTW 推 0x679 的节奏
  // 跟着音频走（实测 8~30 ms 抖动），它在动，我们任何固定回发窗口都可能落进
  // 下一帧的起始位 → 同 ID 同步起步 → 位错误连读 32 次 → TEC 256 → BUS OFF。
  // 所以帧率本身就是判据：车机在高速主动推 = 这一段总线归它，我们一帧都不发。
  uint32_t ambRxIntervalMs=0;
  // 车机自己用过的最大亮度（d4）。我们发的亮度必须落在这个已验证范围内，
  // 直接写 255 可能被当成非法值被降级成暗光。
  uint8_t ambBrightPeak=160, ambCarD4=0;
};
static portMUX_TYPE lightingSettingsMux=portMUX_INITIALIZER_UNLOCKED;
static LightingRuntime lightingState;
static bool lightingPermission=false;
static uint8_t lightingBrakeMode=0;
// 氛围闪设置：单独存 NVS key「ambBlink」，不动作者 features.lighting 位域
// （bit3 远光爆闪 / bit4 后雾灯已被占用）。
// bit0=开关 bit1-3=预设(1-7) bit4=模式(0暗闪/1双色) bit8=已写入标记
static bool lightingAmbientEnabled=false;
static uint8_t lightingAmbientPreset=5u;   // 默认红（抓到的 7 色之一）
static uint8_t lightingAmbientMode=0u;     // 0=单色呼吸 1=双色交替
static uint8_t lightingAmbientColor2=0u;   // 交替色2：0=车机当前色 1-7=预设
// 呼吸三参数：最亮亮度 / 熄灭亮度 / 频率百分比（100=跟随转向灯，20 最慢，200 最快）
static uint8_t lightingAmbientHi=255u, lightingAmbientLo=0u, lightingAmbientRate=100u;
static uint32_t lightingAmbientTxOk=0, lightingAmbientTxFail=0;
// 远光按秒配置；后雾灯按完整亮灭次数配置。
// 远光 highSec=0 表示「手动停止」：无限闪，直到真实拨杆停止（往内 PULL / 往外 PUSH 均可）。
// 远光触发是二合一：三连拨走时长档；按住拨杆超过 220 ms 转按住模式、松手停，此时 highSec 不生效。
// 远光自动档/手动档都已去除作者的提前停止路径（自发帧回显误判 + stalk 200ms 过期），
// 停止只由时长到点、真实拨杆手势或松手决定。
// 远光默认 6 s，范围 2-15 s；旧 lightingSec 标量只用于迁移。
static uint8_t lightingHighSec=6u;
static constexpr uint8_t LIGHTING_SEC_MIN=2u, LIGHTING_SEC_MAX=15u;
static constexpr uint8_t LIGHTING_SEC_MANUAL=0u;  // 仅远光有效：手动停止，无限闪
static uint32_t lightingTxOk=0,lightingTxFail=0;
// 拿不到 TX 屏障而整个 tick 直接返回的次数。灯光优先级 1，
// 与免重启 replay / SmartShift 抢同一把锁；这里计数用于判断频闪抖动来源。
static volatile uint32_t lightingSvcBusy=0;
static bool lightingApSnapshot(uint32_t now) {
  portENTER_CRITICAL(&stateMux);
  const bool ap=gateAPActive, valid=dasAutopilotStateValid;
  const uint8_t state=dasAutopilotState4;
  const uint32_t ms=lastDASStatusMillis;
  portEXIT_CRITICAL(&stateMux);
  // No reference harness exception: missing DAS data always closes the gate.
  return valid && ms!=0u && lightingApGateActivePure(ap,valid,state,ms,now);
}
// Separate real-vehicle engineering build. This is not a bench-only flag and
// cannot establish that a road is closed. This flag labels the build only.
#if defined(P4_LIGHTING_CLOSED_COURSE) && P4_LIGHTING_CLOSED_COURSE == 1
static constexpr bool lightingCourseOutput=true;
#else
static constexpr bool lightingCourseOutput=false;
#endif
// Both hardware inputs feed the unmodified 4.10 run state machine.
static bool lightingApInputFresh(const LightingRuntime &s,uint32_t now){
  const auto input=activeProfileHighBeamInput();
  return input==HIGH_BEAM_INPUT_STALK ?
    s.stalk.valid&&uint32_t(now-s.stalk.ms)<=200u :
    input==HIGH_BEAM_INPUT_BUTTON&&s.apInput.sampleMs!=0u&&
    uint32_t(now-s.apInput.sampleMs)<=LIGHTING_AP_BUTTON_FRESH_MS;
}
static void lightingApObserveEdge(LightingRuntime &s,bool authorized,bool edge,bool quiet,uint32_t now){
  const bool wasRunning=s.run.running;
  lightingAp1RunStepPure(s.run,authorized,edge,quiet,now);
  if(edge){s.hbEdgeCount++;s.lastHbEdgeMs=now;}
  if(s.run.running&&!wasRunning){
    s.train.spent=false;s.train.attempts=0u;s.train.lastTrainMs=0u;s.rearmCount++;
  }
}
// Only experimental scoped turn require the isolated bench build.
// Blind ambient and closed-course automatic fog are independent opt-ins.
#if defined(P4_LIGHTING_ISOLATED_BENCH) && P4_LIGHTING_ISOLATED_BENCH == 1
static constexpr bool lightingBenchOutput=true;
#else
static constexpr bool lightingBenchOutput=false;
#endif
static bool lightingBlindAmbientSupported(){
  return !vehicleProfileSetupMode&&!vehicleProfileNvsError&&activeProfileBodyControlsSupported();
}
static bool lightingApInputSupported(){
  return activeProfileHighBeamInput()!=HIGH_BEAM_INPUT_NONE;
}
static bool lightingAutoFogOutputSupported(){
  return !vehicleProfileSetupMode&&!vehicleProfileNvsError&&activeProfileBodyControlsSupported();
}
struct LightingAutomationDiagnostics {
  uint32_t epoch=0;
  LightingBlindObservation blind[3]={};
  LightingDecelState decel={};
};
static LightingAutomationDiagnostics lightingAutomation;
static inline LightingAmbientBlindSample lightingAmbientBlindSnapshot(uint32_t now){
  const auto &s=lightingAutomation.blind[P4_PARTY];
  return {lightingBlindFreshPure(s,now),lightingBlindWarningPure(s,now),false,false,s.ms};
}
// Canonical byte-only schema; older individual keys are read-only migration inputs.
struct LightingConfig {
  uint8_t version=9, permission=0, brakeMode=0, high=0, fog=0,
      highSec=6, fogSec=6, highTrig=0, fogTrig=1, half=70, share=50,
      ambient=0, preset=5, mode=0, hi=255, lo=0, rate=100, color2=0;
  uint8_t blind=0, blindColor=5, blindDay=100, blindNight=40;
  uint8_t blindScope=BLIND_FRONT_AND_PANELS, reserved[7]={}; // Retain v7 offsets after retiring AP ambient settings.
  uint8_t fogAuto=0, fogMinKph=40, fogDecelX10=50, fogWindow=5, fogAutoCount=5, fogCooldown=10;
};
static_assert(sizeof(LightingConfig)==36,"lighting record format");
static constexpr configtxn::Keys lightingConfigKeys{"ltCfgA","ltCfgB","ltCfgCommit"};
static bool lightingConfigOk=true;
static LightingConfig lightingAmbientConfig;
static uint8_t lightingAmbTmpPrevPreset=5u;
static bool lightingAmbTmpPrevEnabled=false;
static uint8_t lightingAmbTmpActive=0u;
static uint32_t lightingAmbTmpUntil=0u;
static bool lightingConfigValid(const LightingConfig &c){
  return c.version==9&&c.permission<=1&&c.brakeMode<=2&&c.high<=1&&c.fog<=1&&
    (c.highSec==0||(c.highSec>=LIGHTING_SEC_MIN&&c.highSec<=LIGHTING_SEC_MAX))&&
    c.fogSec>=LIGHTING_SEC_MIN&&c.fogSec<=LIGHTING_SEC_MAX&&c.highTrig<=LIGHTING_HIGH_TRIG_MAX&&
    c.fogTrig<=1&&c.half>=LIGHTING_HIGH_HALF_MIN_MS&&c.half<=LIGHTING_HIGH_HALF_MAX_MS&&
    c.share>=20&&c.share<=80&&c.ambient<=1&&lightingAmbientPresetValidPure(c.preset)&&
    c.mode<=1&&c.lo<=128&&c.hi>c.lo&&c.rate>=LIGHTING_AMBIENT_RATE_MIN&&
    c.rate<=LIGHTING_AMBIENT_RATE_MAX&&c.color2<=LIGHTING_AMBIENT_PRESET_COUNT&&
    c.blind<=1&&c.blindScope<=BLIND_FULL_SIDE&&
    lightingAmbientPresetValidPure(c.blindColor)&&c.blindDay<=100&&c.blindNight<=100&&
    c.fogAuto<=1&&c.fogMinKph>=30&&c.fogMinKph<=120&&
    c.fogDecelX10>=40&&c.fogDecelX10<=80&&c.fogWindow>=3&&c.fogWindow<=8&&
    c.fogAutoCount>=1&&c.fogAutoCount<=LIGHTING_FOG_AUTO_MAX_COUNT&&c.fogCooldown>=1&&c.fogCooldown<=60;
}
static LightingConfig lightingConfigSnapshot(){
  portENTER_CRITICAL(&lightingSettingsMux);
  LightingConfig c=lightingAmbientConfig;
  c.permission=lightingPermission;c.brakeMode=lightingBrakeMode;c.high=lightingHighStrobePermission;
  c.fog=lightingRearFogPermission;c.highSec=lightingHighSec;c.fogSec=lightingFogSec;
  c.highTrig=lightingHighTrigger;c.fogTrig=lightingFogTrigger;c.half=lightingHighHalfMs;c.share=lightingHighShare;
  c.ambient=lightingAmbTmpActive?lightingAmbTmpPrevEnabled:lightingAmbientEnabled;
  c.preset=lightingAmbTmpActive?lightingAmbTmpPrevPreset:lightingAmbientPreset;
  c.mode=lightingAmbientMode;c.hi=lightingAmbientHi;c.lo=lightingAmbientLo;c.rate=lightingAmbientRate;c.color2=lightingAmbientColor2;
  portEXIT_CRITICAL(&lightingSettingsMux);return c;
}
// Caller owns settings lock (or is at startup).
static void lightingConfigApplyLocked(const LightingConfig &c){
  lightingAmbientConfig=c;
  lightingAutomation=LightingAutomationDiagnostics{};
  lightingPermission=c.permission;lightingBrakeMode=c.brakeMode;lightingHighStrobePermission=c.high;
  lightingRearFogPermission=c.fog;lightingHighSec=c.highSec;lightingFogSec=c.fogSec;
  lightingHighTrigger=c.highTrig;lightingFogTrigger=c.fogTrig;lightingHighHalfMs=c.half;lightingHighShare=c.share;
  lightingAmbientEnabled=c.ambient;lightingAmbientPreset=c.preset;lightingAmbientMode=c.mode;
  lightingAmbientHi=c.hi;lightingAmbientLo=c.lo;lightingAmbientRate=c.rate;lightingAmbientColor2=c.color2;
  lightingAmbTmpActive=0;lightingAmbTmpUntil=0;
  lightingState=LightingRuntime{};lightingState.strobe.manualStop=(c.highSec==0);
}
static void lightingSettingsLoad(){
  LightingConfig c;size_t n=0;
  const auto state=configtxn::load("features",lightingConfigKeys,reinterpret_cast<uint8_t*>(&c),sizeof(c),n);
  // v9 is the first record that can explicitly opt into the new hard mode.
  if(state==configtxn::Result::Valid&&c.version<9u){
    if(c.brakeMode==2u)c.brakeMode=0u;
    if(c.version<=7u)c.blindScope=BLIND_PANELS;
    if((c.version==7u||c.version==8u)&&n==sizeof(c))c.version=9;
  }
  memset(c.reserved,0,sizeof(c.reserved));
  // v1-v5 stored manual seconds; v6 stored complete cycles for both.
  // v7 restores manual seconds, keeping automatic count and saved permissions.
  if(state==configtxn::Result::Valid&&((n==18u&&c.version==1u)||(n==30u&&c.version==2u)||(n==36u&&c.version>=3u&&c.version<=6u))){
    const uint8_t oldVersion=c.version;
    const bool oldUnits=oldVersion==6u?(c.fogSec>=1u&&c.fogSec<=75u&&c.fogAutoCount>=1u&&c.fogAutoCount<=30u):
      (c.fogSec>=2u&&c.fogSec<=15u&&(oldVersion<3u||(c.fogAutoCount>=2u&&c.fogAutoCount<=6u&&c.fogCooldown>=10u)));
    if(oldUnits){
      if(oldVersion==6u){const uint8_t seconds=uint8_t((c.fogSec+4u)/5u);c.fogSec=seconds<2u?2u:seconds;}
      else if(oldVersion>=3u)c.fogAutoCount=uint8_t(c.fogAutoCount*5u);
      c.version=9;n=sizeof(c);
      if(lightingConfigValid(c)){if(oldVersion<4u)c.blind=0;if(oldVersion<5u)c.fogAuto=0;}
    }
  }
  lightingConfigOk=state==configtxn::Result::Valid&&n==sizeof(c)&&lightingConfigValid(c);
  if(state==configtxn::Result::Missing){
    c={};
    ConfigReadPreferences p;
    lightingConfigOk=p.begin("features",true);
    if(lightingConfigOk){
      uint32_t raw=p.getUInt("lightingLite",p.getUInt("lighting",0)&~0x18u);
      if(raw && ((raw&~0x11fu)!=0u||!(raw&0x100u)||((raw>>1)&3u)>2))lightingConfigOk=false;
      if(raw){c.permission=raw&1u;c.brakeMode=((raw>>1)&3u)==1u?1u:0u;c.high=(raw>>3)&1u;c.fog=(raw>>4)&1u;}
      uint32_t sec=p.getUInt("lightingSec",0);if(sec){c.highSec=sec&255u;const uint32_t f=(sec>>8)&255u;if(f<2u||f>15u)lightingConfigOk=false;else c.fogSec=uint8_t(f);}
      const uint32_t trigger=p.getUInt("highTrig",0);
      // Legacy value 2 has two incompatible meanings across releases.
      // Preserve unambiguous values only; ambiguous enabled high beam is disarmed.
      if(trigger==2u){c.highTrig=0;c.high=0;}else if(trigger==3u)c.highTrig=2;else if(trigger<=1u)c.highTrig=trigger;else lightingConfigOk=false;
      uint32_t fg=p.getUInt("fogTrig",1),half=p.getUInt("highHalf",70);
      if(fg>1u||half>250u)lightingConfigOk=false;else{c.fogTrig=fg;c.half=half;}
      c.share=p.getUChar("highShare",50);
      uint32_t amb=p.getUInt("ambBlinkLite",0);
      if(amb){if(!(amb&0x100u)||(amb&~0x11fu))lightingConfigOk=false;c.ambient=amb&1u;c.preset=(amb>>1)&7u;c.mode=(amb>>4)&1u;}
      uint32_t tune=p.getUInt("ambTune",0);
      if(tune){if(!(tune&0x1000000u))lightingConfigOk=false;c.hi=tune&255u;c.lo=(tune>>8)&255u;c.rate=(tune>>16)&255u;}
      uint32_t alt=p.getUInt("ambAlt",0);
      if(alt){if(!(alt&0x100u))lightingConfigOk=false;c.mode=alt&1u;c.color2=(alt>>1)&7u;}
      lightingConfigOk=lightingConfigOk&&configReadHealthy(p)&&lightingConfigValid(c);
    }
  }
  if(!lightingConfigOk)c={};
  portENTER_CRITICAL(&lightingSettingsMux);
  lightingConfigApplyLocked(c);portEXIT_CRITICAL(&lightingSettingsMux);
}
static bool lightingConfigSave(const LightingConfig &candidate){
  if(!lightingConfigValid(candidate)||!canTxBarrierMutex||
     xSemaphoreTake(canTxBarrierMutex,pdMS_TO_TICKS(100))!=pdTRUE)return false;
  const bool ok=configtxn::save("features",lightingConfigKeys,reinterpret_cast<const uint8_t*>(&candidate),sizeof(candidate));
  portENTER_CRITICAL(&lightingSettingsMux);
  const auto prior=lightingState;
  lightingConfigOk=ok;
  lightingConfigApplyLocked(ok?candidate:LightingConfig{});
  // Saving clears the hold and pedal samples. Keep only what is needed
  // to return an outstanding dynamic request to the current OEM template.
  if(ok&&prior.dynSent&&prior.body.valid&&prior.epoch==canTxBarrierState.epoch&&
     uint32_t(millis()-prior.body.ms)<=1500u){
    lightingState.epoch=prior.epoch;
    lightingState.body=prior.body;
    lightingState.dynSent=true;
    lightingState.lastBodyAttempt=prior.lastBodyAttempt;
  }
  if(prior.ambApplied||prior.ambScopedActive){
    auto &next=lightingState;
    next.epoch=prior.epoch;
    next.ambOverride=prior.ambOverride;next.ambApplied=prior.ambApplied;next.ambAppliedOwner=prior.ambAppliedOwner;next.ambCarValid=prior.ambCarValid;next.ambCarMs=prior.ambCarMs;
    next.ambBlindAppliedZones=prior.ambBlindAppliedZones;next.ambZones=prior.ambZones;next.ambScopedActive=prior.ambScopedActive;
    next.ambRestoreValid=prior.ambRestoreValid;next.ambPaceMs=prior.ambPaceMs;
    next.ambFollowSlot=prior.ambFollowSlot;
    next.ambRxAnyMs=prior.ambRxAnyMs;next.ambRxIntervalMs=prior.ambRxIntervalMs;
    next.ambLastValid=prior.ambLastValid;next.ambLastMs=prior.ambLastMs;
    next.ambPrevValid=prior.ambPrevValid;
    memcpy(next.ambCar,prior.ambCar,7);memcpy(next.ambRestore,prior.ambRestore,7);
    memcpy(next.ambLast,prior.ambLast,7);memcpy(next.ambPrev,prior.ambPrev,7);
  }
  // Even on a failed write, retain only a bounded release
  // of an owned lamp when a fresh genuine OFF request is still known.
  if(lightingAutoFogOutputSupported()&&prior.strobe.fogOn&&
     prior.strobe.fog.valid&&uint32_t(millis()-prior.strobe.fog.ms)<=1500u&&
     !(prior.strobe.fog.data[2]&0x80u)){
    auto &next=lightingState;
    next.epoch=prior.epoch;next.strobe.fog=prior.strobe.fog;
    next.strobe.fogOn=true;next.strobe.fogRelease=true;next.strobe.fogAutomatic=prior.strobe.fogAutomatic;
    next.strobe.fogProgressMs=prior.strobe.fogRelease?prior.strobe.fogProgressMs:millis();
  }
  // Never resume the previous lighting action after any configuration commit.
  portEXIT_CRITICAL(&lightingSettingsMux);
  xSemaphoreGive(canTxBarrierMutex);return ok;
}
static bool lightingAmbientTemporary(uint8_t preset,uint16_t seconds){
  if(!lightingAmbientPresetValidPure(preset))return false;
  const uint32_t now=(uint32_t)millis();
  portENTER_CRITICAL(&lightingSettingsMux);
  if(!lightingConfigOk){portEXIT_CRITICAL(&lightingSettingsMux);return false;}
  if(!lightingAmbTmpActive){
    lightingAmbTmpPrevPreset=lightingAmbientPreset;
    lightingAmbTmpPrevEnabled=lightingAmbientEnabled;
  }
  lightingAmbientEnabled=true;
  lightingAmbientPreset=preset;
  lightingAmbTmpActive=1u;
  lightingAmbTmpUntil=seconds?(now+uint32_t(seconds)*1000u):0u;
  portEXIT_CRITICAL(&lightingSettingsMux);
  return true;
}

static void lightingAmbientTemporaryRestore(){
  portENTER_CRITICAL(&lightingSettingsMux);
  if(lightingAmbTmpActive){
    lightingAmbientEnabled=lightingAmbTmpPrevEnabled;
    lightingAmbientPreset=lightingAmbTmpPrevPreset;
  }
  lightingAmbTmpActive=0u;
  lightingAmbTmpUntil=0u;
  portEXIT_CRITICAL(&lightingSettingsMux);
}

static void lightingAmbientTemporaryTick(uint32_t now){
  if(!lightingAmbTmpActive||!lightingAmbTmpUntil)return;
  if(int32_t(now-lightingAmbTmpUntil)>=0)lightingAmbientTemporaryRestore();
}

static bool lightingAmbientSave(bool enabled,uint8_t preset,uint8_t mode){auto c=lightingConfigSnapshot();c.ambient=enabled;c.preset=preset;c.mode=mode;return lightingConfigSave(c);}
static bool lightingAmbientTuneSave(uint8_t hi,uint8_t lo,uint8_t rate){auto c=lightingConfigSnapshot();c.hi=hi;c.lo=lo;c.rate=rate;return lightingConfigSave(c);}
static bool lightingAmbientAltSave(uint8_t mode,uint8_t color2){auto c=lightingConfigSnapshot();c.mode=mode;c.color2=color2;return lightingConfigSave(c);}
static bool lightingHighTriggerSave(uint8_t trig){auto c=lightingConfigSnapshot();c.highTrig=trig;return lightingConfigSave(c);}
static bool lightingFogTriggerSave(uint8_t trig){auto c=lightingConfigSnapshot();c.fogTrig=trig;return lightingConfigSave(c);}
static bool lightingHighHalfSave(uint32_t half){if(half>255u)return false;auto c=lightingConfigSnapshot();c.half=half;return lightingConfigSave(c);}
static bool lightingHighShareSave(uint8_t share){auto c=lightingConfigSnapshot();c.share=share;return lightingConfigSave(c);}
static bool lightingSecsSave(uint8_t highSec,uint8_t fogSec){auto c=lightingConfigSnapshot();c.highSec=highSec;c.fogSec=fogSec;return lightingConfigSave(c);}
static bool lightingSettingsSave(bool permission,uint8_t brakeMode,bool highStrobe=false,bool rearFog=false){auto c=lightingConfigSnapshot();c.permission=permission;c.brakeMode=brakeMode;c.high=highStrobe;c.fog=rearFog;return lightingConfigSave(c);}
// Software ownership only; a genuine OEM command relinquishes its addressed
// regions, but is not physical lamp feedback.
static void lightingAmbientSyncZoneStatus(LightingRuntime &s){
  if(!s.ambScopedActive)return;
  s.ambBlindAppliedZones=lightingZoneOwnerMask(s.ambZones,LightingAmbientOwner::Blind);
  const auto turn=lightingZoneOwnerMask(s.ambZones,LightingAmbientOwner::Turn);
  s.ambAppliedOwner=s.ambBlindAppliedZones?LightingAmbientOwner::Blind:turn?LightingAmbientOwner::Turn:LightingAmbientOwner::None;
  s.ambApplied=s.ambOverride=s.ambAppliedOwner!=LightingAmbientOwner::None;
}
static void lightingObserve(uint8_t bus,uint32_t id,uint8_t dlc,const uint8_t *data,uint32_t epoch,uint32_t ms){
  if(!data||dlc>8u||id>0x7ffu||epoch==0u)return;
  const bool ap=lightingApSnapshot(ms);
  portENTER_CRITICAL(&lightingSettingsMux);
  if(lightingState.epoch!=epoch){
    if(lightingState.epoch&&int32_t(epoch-lightingState.epoch)<0){portEXIT_CRITICAL(&lightingSettingsMux);return;}
    lightingState=LightingRuntime{};lightingState.epoch=epoch;lightingState.strobe.manualStop=(lightingHighSec==LIGHTING_SEC_MANUAL);
  }
  auto &s=lightingState;
  if(lightingAutomation.epoch!=epoch){
    if(!lightingAutomation.epoch||int32_t(epoch-lightingAutomation.epoch)>0){
      lightingAutomation=LightingAutomationDiagnostics{};lightingAutomation.epoch=epoch;
    }
  }
  if(lightingAutomation.epoch==epoch){
    if(id==0x39bu&&bus<3u)lightingBlindObservePure(lightingAutomation.blind[bus],data,dlc,ms);
    if(id==0x257u&&bus==P4_PARTY){
      const auto &c=lightingAmbientConfig;
      lightingDecelObservePure(lightingAutomation.decel,data,dlc,ms,lightingConfigOk&&c.fogAuto,
          c.fogMinKph,c.fogDecelX10,c.fogWindow,c.fogCooldown);
    }
  }
  if(bus==P4_CHASSIS&&id==0x118u)lightingObserveAcceleration(s.brakeContext,data,dlc,ms);
  if(bus==P4_BODY&&(id==0x3e2u||id==0x3e3u)){
    const unsigned side=id==0x3e2u?0u:1u;
    s.brakeContext.lampMs[side]=ms;
    s.brakeContext.lampOn[side]=dlc>=1u&&(data[0]&3u)==1u;
  }
  if(bus==P4_CHASSIS&&id==0x145u)lightingBrakeObserveEsp(s.brake[0],data,dlc,ms);
  if(bus==P4_CHASSIS&&id==0x39du)lightingBrakeObserveIbst(s.brake[1],data,dlc,ms);
  if(bus==P4_BODY){
    const auto input=activeProfileHighBeamInput();
    if(s.apInputKind!=uint8_t(input)){s.run={};s.train={};s.apInput={};s.apInputKind=uint8_t(input);}
    const bool nativeOwns=input==HIGH_BEAM_INPUT_BUTTON&&lightingConfigOk&&lightingPermission&&ap;
    const bool genuineButton=lightingStrobeObserveFog(s.strobe,id,dlc,data,ms,nativeOwns);
    if(genuineButton&&input==HIGH_BEAM_INPUT_BUTTON){
      const bool edge=lightingApInputButtonEdge(s.apInput,nativeOwns,(data[5]&0x80u)!=0u,ms);
      lightingApObserveEdge(s,nativeOwns,edge,true,ms);
    }
    if(id==0x3f5u&&dlc>=5u){s.beam5=lightingHighBeamControlStatePure(data);s.beamD4=data[4];s.beam5Ms=ms;}
    if(id==0x3f6u&&dlc>=1u){s.beam6=lightingHighBeamLeftStatusPure(data);s.beam6Right=(data[0]>>6)&3u;s.beam6Ms=ms;}
    // 转向灯两组灯：抓包无法证明哪个 ID 对应哪一侧，两个相位都独立喂。
    if(id==0x3e2u&&dlc>=1u)lightingAmbientPhaseObservePure(s.ambPhase2,(data[0]&0x10u)!=0u,ms);
    if(id==0x3e3u&&dlc>=1u)lightingAmbientPhaseObservePure(s.ambPhase3,(data[0]&0x10u)!=0u,ms);
    // 车机氛围灯 0x679：自己发的帧会回环。回显判定必须比较「我们完全掌控的
    // 字段」d1-d6（RGB + 亮度 + 模式/区域），不能只比 RGB——amb6 只比 RGB 时，车机
    // 改亮度但颜色不变的帧会被当成回显，既不补发也不更新恢复色，亮度就跟着
    // 车机当前值走了。d0 的 OEM enable/power 位也必须匹配；不比较动态效果字段。
    if(id==0x679u&&dlc==7u){
      // 车机在不在推：把「我们自己发出去的回环」排除掉就行（逐字节等于上一帧
      // 发出的内容），比走 echo 判定更可靠 —— echo 会因为颜色相同把我们自己
      // 的回环和车机的真帧混在一起。
      const bool recentLast=s.ambLastValid&&uint32_t(ms-s.ambLastMs)<LIGHTING_AMBIENT_ECHO_WINDOW_MS&&
        ((data[0]^s.ambLast[0])&7u)==0&&memcmp(data+1,s.ambLast+1,6)==0;
      const bool recentPrev=s.ambPrevValid&&uint32_t(ms-s.ambLastMs)<LIGHTING_AMBIENT_ECHO_WINDOW_MS&&
        ((data[0]^s.ambPrev[0])&7u)==0&&memcmp(data+1,s.ambPrev+1,6)==0;
      const bool pendingEcho=s.ambPreparedValid&&((data[0]^s.ambPrepared[0])&7u)==0&&memcmp(data+1,s.ambPrepared+1,6)==0;
      const bool echo=recentLast||recentPrev||pendingEcho;
      if(!echo){
        if(s.ambRxAnyMs!=0u)s.ambRxIntervalMs=ms-s.ambRxAnyMs;
        s.ambRxAnyMs=ms;
        // 记录车机实际用过的亮度范围，作为我们写入 d4 的安全上限。
        s.ambCarD4=data[4];
        if(data[4]>s.ambBrightPeak&&data[4]<=200u)s.ambBrightPeak=data[4];
        // 始终记下最近的车机原色：闪烁结束要还这一帧，音潮律动下就是当前色。
        memcpy(s.ambRestore,data,7);s.ambRestoreValid=true;
        // 接管期间模板冻结，不再跟着车机的音乐节奏改结构/亮度上限。
        memcpy(s.ambCar,data,7);s.ambCarMs=ms;s.ambCarValid=true;
        s.ambFollowSlot=LightingRuntime::FollowSlot::Open;
        lightingZoneObserve(s.ambZones,data,ms);lightingAmbientSyncZoneStatus(s);
        // 只有车机 0x679 的内容（RGB+亮度+模式）真正变化才算新事件。音潮律动
        // 会以 20 ms 节奏持续推相同内容的帧，若每帧都置 pending，就等于每 10 ms
        // （TX_MIN_GAP）注入一帧、跑满 core0 饿死 IDLE0 喂狗 → TASK_WDT 热重启。
        const bool sigChanged=!s.ambCarSigValid||memcmp(data+1,s.ambCarSig,6)!=0;
        if(sigChanged){
          memcpy(s.ambCarSig,data+1,6);s.ambCarSigValid=true;
          if(s.ambOverride)s.ambCarPending=true;
        }
      }
    }
    if((id==0x249u&&dlc==4u)||(id==0x3e9u&&dlc==8u)){
      auto &t=id==0x249u?s.stalk:s.body;
      const bool stalk=id==0x249u;
      const bool ownStrobe=stalk&&lightingStrobeEcho249(s.strobe,data,ms);
      const bool echo=ownStrobe||((!stalk||!lightingStrobeOwns249(s.strobe))&&t.sent&&uint32_t(ms-t.sentMs)<(stalk?700u:200u)&&
        (stalk?((data[1]&0xf0u)==(t.last[1]&0xf0u)&&memcmp(data+2,t.last+2,2)==0):memcmp(data,t.last,6)==0));
      const bool checksum=stalk?data[0]==leftStalkChecksumPure(data,data[1]&15u):data[7]==teslaAdditiveChecksumPure(0x3e9u,data);
      if(!echo&&checksum){
        t.valid=true;t.ms=ms;memcpy(t.data,data,dlc);
        if(!stalk||(s.train.left==0&&!lightingStrobeOwns249(s.strobe)))t.counter=stalk?(data[1]&15u):(data[6]>>4);
        if(stalk){
          if(activeProfileHighBeamInput()!=HIGH_BEAM_INPUT_BUTTON)
            lightingStrobeObserve249(s.strobe,data,ms,lightingHighStrobePermission&&lightingHighStrobeSupported());
          const uint8_t push=(data[1]>>4)&3u;
          if(activeProfileHighBeamInput()==HIGH_BEAM_INPUT_STALK){
            const bool edge=push==2u&&s.prevPush!=2u;
            const bool quiet=s.train.lastTrainMs==0u||
              uint32_t(ms-s.train.lastTrainMs)>=((uint32_t)LIGHTING_AP1_PUSH_FRAMES*LIGHTING_AP1_PUSH_SPACING_MS+LIGHTING_AP1_CAR_PUSH_SETTLE_MS);
            lightingApObserveEdge(s,lightingPermission&&lightingConfigOk&&ap,edge,quiet,ms);
          }
          s.prevPush=push;if(push==2u)s.carPushMs=ms;
        }
      }
    }
  }
  portEXIT_CRITICAL(&lightingSettingsMux);
}
// 生成下一帧氛围闪。调用方持有 lightingSettingsMux 与 TX 屏障；帧在解锁后发送。
//
// 单色呼吸：接管期间 RGB 永远是要选的颜色，只有亮度随转向灯周期起伏；
// 原车高速推送时完全暂停联动，优先让给车机；
// 退出时只还一帧最近的车机原色，之后完全交还车机。
// Shared presentation generator; the legacy adapter keeps its existing raw
// scale, while the candidate zoned adapter uses DBC brightness percent.
static LightingAmbientIntent lightingAmbientEffect(const LightingRuntime &s,
    LightingAmbientOwner owner,uint32_t now,bool scoped,uint8_t zones){
  LightingAmbientIntent out{};out.owner=owner;out.zones=zones;
  if(owner==LightingAmbientOwner::None)return out;
  const auto &c=lightingAmbientConfig;
  if(owner==LightingAmbientOwner::Blind){
    const auto &color=LIGHTING_AMBIENT_PRESETS[lightingAmbientPresetIndexPure(c.blindColor)];
    out.r=color.r;out.g=color.g;out.b=color.b;
    out.level=lightingAmbientBlindLevel(lightingAmbientBlindSnapshot(now),c.blindDay,c.blindNight);
    return out;
  }
  const bool left=scoped?bool(zones&LIGHTING_LEFT_SIDE):s.ambPhase2.timing;
  const bool right=scoped?bool(zones&LIGHTING_RIGHT_SIDE):s.ambPhase3.timing;
  const bool useLeft=left&&(!right||s.ambPhase2.lastOnMs>=s.ambPhase3.lastOnMs);
  const auto &phase=useLeft?s.ambPhase2:s.ambPhase3;
  const uint8_t hi=lightingAmbientHi,lo=lightingAmbientLo>hi?hi:lightingAmbientLo;
  uint8_t preset=lightingAmbientPreset;
  uint8_t level=hi;
  if(lightingAmbientMode==1u){
    preset=lightingAmbientPhaseOnPure(phase,now)?lightingAmbientPreset:lightingAmbientColor2;
  }else level=lightingAmbientBreathPure(phase,now,lo,hi,lightingAmbientRate);
  if(!preset){
    const auto *base=s.ambRestoreValid?s.ambRestore:s.ambFrozen;
    out.r=base[1];out.g=base[2];out.b=base[3];out.baseColor=scoped;
  }else{
    const auto &color=LIGHTING_AMBIENT_PRESETS[lightingAmbientPresetIndexPure(preset)];
    out.r=color.r;out.g=color.g;out.b=color.b;
  }
  out.level=scoped?uint8_t((uint16_t(level)*100u+127u)/255u):level;
  return out;
}
static uint8_t lightingScopedTurnZones(const LightingRuntime &s,uint32_t now,uint8_t warning){
  if(!lightingConfigOk||!lightingAmbientEnabled)return 0;
  if(!warning&&!lightingBenchOutput)return 0;
  // Suppress the entire warning side even if a requested zone has no baseline.
  uint8_t zones=0;
  if(!(warning&LIGHTING_LEFT_SIDE)&&lightingAmbientPhaseActivePure(s.ambPhase2,now))zones|=LIGHTING_LEFT_SIDE;
  if(!(warning&LIGHTING_RIGHT_SIDE)&&lightingAmbientPhaseActivePure(s.ambPhase3,now))zones|=LIGHTING_RIGHT_SIDE;
  return zones;
}
// Live warning intent is independent of the OEM baseline and enqueued effects.
static uint8_t lightingBlindRequestedZones(uint32_t epoch,uint32_t now){
  const auto &config=lightingAmbientConfig;
  if(!lightingConfigOk||!config.blind||lightingAutomation.epoch!=epoch||
     !lightingAmbientBlindActive(lightingAmbientBlindSnapshot(now),now,500u))return 0;
  const auto &source=lightingAutomation.blind[P4_PARTY];
  return lightingAmbientBlindZonesPure(true,source.left,source.right,config.blindScope);
}
static bool lightingAmbientStepLocked(LightingRuntime &s,uint32_t now,CanFrame &out){
  const bool templateFresh=s.ambCarValid&&uint32_t(now-s.ambCarMs)<=LIGHTING_AMBIENT_TEMPLATE_MAX_AGE_MS;
  const bool carLive=s.ambRxAnyMs!=0u&&uint32_t(now-s.ambRxAnyMs)<=240u;
  const bool carBusy=carLive&&s.ambRxIntervalMs!=0u&&s.ambRxIntervalMs<=LIGHTING_AMBIENT_CAR_BUSY_MS;
  const bool turn=lightingConfigOk&&lightingAmbientEnabled&&
    (lightingAmbientPhaseActivePure(s.ambPhase2,now)||lightingAmbientPhaseActivePure(s.ambPhase3,now));
  const bool blindSupported=lightingBlindAmbientSupported();
  const uint8_t desiredBlindZones=blindSupported?lightingBlindRequestedZones(s.epoch,now):0u;
  const bool verifiedBlind=desiredBlindZones!=0u;
  if(!blindSupported&&s.ambScopedActive){
    lightingZoneYield(s.ambZones);lightingAmbientSyncZoneStatus(s);s.ambScopedActive=false;
  }
  if(!lightingBenchOutput&&s.ambScopedActive&&!verifiedBlind){
    lightingZoneExpire(s.ambZones,now);lightingAmbientSyncZoneStatus(s);
    if(!s.ambApplied)s.ambScopedActive=false;
  }
  const bool scoped=blindSupported&&(verifiedBlind||s.ambScopedActive||(lightingBenchOutput&&s.ambZones.enabled));
  // Release an earlier whole-cabin effect before starting a scoped warning.
  const bool handoff=scoped&&s.ambApplied&&!s.ambScopedActive;
  const auto owner=handoff?LightingAmbientOwner::None:
    lightingAmbientChoose(!templateFresh||carBusy,verifiedBlind,turn);
  s.ambOwner=owner;
  s.ambReleasePrepared=false;s.ambScopedPrepared=false;
  if(!templateFresh||carBusy){
    // Yield to the original vehicle; never send even a restore frame during
    // fast OEM streaming.
    s.ambOverride=false;s.ambApplied=false;s.ambAppliedOwner=LightingAmbientOwner::None;s.ambRestoreValid=false;s.ambCarPending=false;s.ambBlindAppliedZones=0;
    lightingZoneYield(s.ambZones);s.ambScopedActive=false;
    if(!templateFresh){s.ambPhase2.timing=false;s.ambPhase3.timing=false;}
    return false;
  }
  uint8_t frame[7];
  if(scoped&&!handoff){
    s.ambScopedActive=true;
    lightingZoneExpire(s.ambZones,now);
    lightingAmbientSyncZoneStatus(s);
    const uint8_t ready=lightingZoneReadyMask(s.ambZones,now);
    // Each zone needs only its own fresh OEM baseline.
    const uint8_t warning=uint8_t(ready&desiredBlindZones);
    const uint8_t other=uint8_t(ready&lightingScopedTurnZones(s,now,desiredBlindZones));
    const LightingAmbientIntent intents[2]={
      lightingAmbientEffect(s,warning?LightingAmbientOwner::Blind:LightingAmbientOwner::None,now,true,warning),
      lightingAmbientEffect(s,other?LightingAmbientOwner::Turn:LightingAmbientOwner::None,now,true,other)};
    s.ambZonePlan=lightingZonePlan(s.ambZones,intents,now);
    if(!s.ambZonePlan.zones)return false;
    memcpy(frame,s.ambZonePlan.frame,7);s.ambScopedPrepared=true;
  }else if(owner==LightingAmbientOwner::None){
    if(!s.ambOverride)return false;
    if(!s.ambApplied){s.ambOverride=false;return false;}
    // 转向灯结束或功能关闭：还一帧最近的车机原色，交还控制权。
    if(uint32_t(now-s.ambPaceMs)<LIGHTING_AMBIENT_TX_MIN_GAP_MS)return false;
    if(!s.ambRestoreValid){s.ambOverride=false;s.ambApplied=false;return false;}
    s.ambReleasePrepared=true;
    memcpy(frame,s.ambRestore,7);
    frame[0]=(uint8_t)((frame[0]&0xF7u)|0x08u);  // 让执行器重新应用原色
  }else{
    // 进入接管：冻结车机模板，后面不再跟车机的音乐节奏走。
    if(!s.ambOverride){
      memcpy(s.ambFrozen,s.ambCar,7);
      if(!s.ambRestoreValid){memcpy(s.ambRestore,s.ambCar,7);s.ambRestoreValid=true;}
      s.ambOverride=true;
    }
    const auto effect=lightingAmbientEffect(s,owner,now,false,0x3fu);
    const uint8_t r=effect.r,g=effect.g,b=effect.b,level=effect.level;
    memcpy(frame,owner==LightingAmbientOwner::Turn?s.ambFrozen:s.ambCar,7);
    // d4/d5 显式写我们的亮度与 0xF9；其余未知字段保留车机模板。
    // 这样即使车机把亮度改回自己的值，我们下一帧仍是设定的亮度。
    frame[1]=r;frame[2]=g;frame[3]=b;frame[4]=level;frame[5]=0xF9u;
    // bit3=value-changed 必须每帧置 1：执行器只在该位为 1 时应用 d4 亮度。
    // amb6 把它改成「仅颜色变化才置位」后，交替模式里亮度帧全被忽略，亮度
    // 就退回跟车机当前值走了。交替两色的区分靠上面 last+prev 的回显过滤。
    frame[0]=(uint8_t)((frame[0]&0xF7u)|0x08u);
  }
  // Both override and restore use the same OEM cadence and TX rate limits.
  const bool carStreaming=s.ambRxAnyMs!=0u&&uint32_t(now-s.ambRxAnyMs)<=40u;
  // New blind effects never free-run. Require a genuine recent OEM frame
  // and an observed non-streaming interval. Legacy turn cadence is unchanged.
  const bool followOnly=s.ambScopedPrepared||handoff||
    owner==LightingAmbientOwner::Blind||(s.ambReleasePrepared&&s.ambAppliedOwner!=LightingAmbientOwner::Turn);
  if(followOnly&&(!carStreaming||s.ambRxIntervalMs<=LIGHTING_AMBIENT_CAR_BUSY_MS))return false;
  if(carStreaming){
    const uint32_t since=uint32_t(now-s.ambRxAnyMs);
    if(since<LIGHTING_AMBIENT_FOLLOW_MIN_MS||since>LIGHTING_AMBIENT_FOLLOW_MAX_MS)return false;
    if(s.ambFollowSlot==LightingRuntime::FollowSlot::Closed)return false;
    if(s.ambFollowSlot==LightingRuntime::FollowSlot::RetryBlind&&
       (!s.ambScopedPrepared||s.ambZonePlan.owner!=LightingAmbientOwner::Blind))return false;
  }else if(!s.ambReleasePrepared&&!s.ambCarPending&&uint32_t(now-s.ambPaceMs)<LIGHTING_AMBIENT_TX_INTERVAL_MS)return false;
  if(uint32_t(now-s.ambPaceMs)<LIGHTING_AMBIENT_TX_MIN_GAP_MS)return false;
  s.ambPreparedValid=true;memcpy(s.ambPrepared,frame,7);
  out.can_id=0x679u;out.can_dlc=7;memcpy(out.data,frame,7);
  return true;
}
static void lightingService(){
  // 上电补发优先：0x331 首帧成功发出前（最多 5 s），灯光不抢 TX 屏障、
  // 不占 TWAI 队列。由 feifanEapNrTick() 更新，总开关
  // FEIFAN_EAP_NR_PRIORITY_HOLD=false 可恢复旧行为。
  if (__atomic_load_n(&eapNrPriorityHold, __ATOMIC_ACQUIRE)) return;
  const uint32_t now=millis();
  if(!canTxBarrierMutex||xSemaphoreTake(canTxBarrierMutex,0)!=pdTRUE){lightingSvcBusy++;return;}
  const uint32_t epoch=canTxBarrierState.epoch;
  const bool transport=!canTxAdministrativeHold&&!canUsbPassive()&&p4CanAllRunning()&&epoch!=0u&&(P4_BODY!=p4CanBusB()||twaiNonSummonAdmissionOpen());
  const bool ap=lightingApSnapshot(now);
  portENTER_CRITICAL(&stateMux);
  const uint8_t gear=gear118Raw;const uint32_t gearMs=gear118Ms;
  portEXIT_CRITICAL(&stateMux);
  portENTER_CRITICAL(&nagCtxMux);
  const bool speedValid=nagCtx.vehicleSpeedValid&&uint32_t(now-nagCtx.lastVehicleSpeedMs)<=500u;
  const int32_t speed=nagPartySpeedKphX100Pure(nagCtx.vehicleSpeedRaw);
  portEXIT_CRITICAL(&nagCtxMux);
  portENTER_CRITICAL(&blinkAMux);
  const bool blinkerBusy=activeTurn!=STALK_IDLE||blinkerTxRequestState.pendingDir!=0u;
  portEXIT_CRITICAL(&blinkAMux);
  CanFrame out={};out.bus=P4_BODY;bool send=false;bool requested=false;uint8_t counter=0;uint8_t strobeKind=0;bool fogPrepared=false,autoFogPrepared=false;
  CanFrame ambOut={};ambOut.bus=P4_BODY;bool ambSend=false;
  uint32_t ambientSeq=0;
  // Shared 4.10 BODY decision, independent of the recovery train.
  CanFrame bodyOut={};bodyOut.bus=P4_BODY;bool bodySend=false;uint8_t bodyCounter=0;bool bodyBeam=false;uint32_t beamBodyMs=0;uint8_t beamBodyData[8]={};
  portENTER_CRITICAL(&lightingSettingsMux);
  auto &s=lightingState;
  if(s.epoch!=epoch){s=LightingRuntime{};s.epoch=epoch;s.strobe.manualStop=(lightingHighSec==LIGHTING_SEC_MANUAL);}
  const bool diagnosticEpoch=lightingAutomation.epoch==epoch;
  const bool decelEvent=diagnosticEpoch&&lightingDecelConsume(lightingAutomation.decel,now);
  if(!transport){s=LightingRuntime{};s.epoch=epoch;s.strobe.manualStop=(lightingHighSec==LIGHTING_SEC_MANUAL);}
  else if(!lightingConfigOk){
    // Persistence fault: no new effects. Only relinquish previously owned outputs.
    if(s.ambApplied||s.ambScopedActive){
      ambSend=lightingAmbientStepLocked(s,now,ambOut);
      ambSend=ambSend&&(s.ambReleasePrepared||
        (s.ambScopedPrepared&&s.ambZonePlan.owner==LightingAmbientOwner::None));
    }
    if(s.strobe.fogRelease&&s.strobe.fogOn){
      lightingStrobeFogTick(s.strobe,now,lightingAutoFogOutputSupported(),false,false);
      if(s.strobe.fogRelease){
        strobeKind=lightingStrobePrepare(s.strobe,s.stalk,now,blinkerBusy,out);
        send=fogPrepared=strobeKind==2u&&!(out.data[2]&0x80u);
        autoFogPrepared=fogPrepared&&s.strobe.fogAutomatic;
      }
    }
  }
  else {
    ambSend=lightingAmbientStepLocked(s,now,ambOut);
    const auto input=activeProfileHighBeamInput();
    if(s.apInputKind!=uint8_t(input)){s.run={};s.train={};s.apInput={};s.apInputKind=uint8_t(input);}
    const bool nativeOwns=input==HIGH_BEAM_INPUT_BUTTON&&lightingPermission&&ap;
    if(nativeOwns){
      lightingStrobeStopHigh(s.strobe);
      s.strobe.release=s.strobe.highSent=false;
    }
    if(!lightingApInputFresh(s,now)){s.run={};s.train={};s.apInput={};}
    lightingAp1RunStepPure(s.run,lightingPermission&&ap&&input!=HIGH_BEAM_INPUT_NONE,false,true,now);
    const bool beam=lightingPermission&&ap&&s.run.running&&!lightingStrobeOwns249(s.strobe);
    bool fresh=false,lit=false,cancel=false;
    lightingBeamReportPure(now,s.beam6Ms,s.beam6,s.beam5Ms,s.beam5,fresh,lit,cancel,s.beamD4,s.beam5Ms!=0u);
    if(fresh)s.beamLitNow=lit;
    LightingAp1TopupEventPure event={};
    bool train=false;
    // 4.10 recovery is a physical stalk replay. A button-only profile has
    // no stalk output channel: do not invent an unverified button waveform.
    if(!beam||input!=HIGH_BEAM_INPUT_STALK)lightingAp1PushResetPure(s.train);
    else if(fresh||s.train.left!=0u){
      const bool wasSpent=s.train.spent;
      train=lightingAp1TopupDuePure(s.train,beam,fresh,lit,s.carPushMs!=0u&&uint32_t(now-s.carPushMs)<120u,s.carPushMs,now,LIGHTING_TOPUP_PROFILE_RETRY,&event);
      if(!wasSpent&&s.train.spent)s.rearmFailCount++;
    }
    const bool driveFresh=lightingBlindAmbientSupported()&&gearMs!=0u&&uint32_t(now-gearMs)<=500u&&speedValid;
    s.brakeDecision=lightingBrakeDecisionPure(s.brake[0],s.brake[1],now,lightingBrakeMode,driveFresh,gear,driveFresh?speed:0,s.brakeContext);
    if(s.brakeDecision.hardTrigger)s.brakeContext.lastHardMs=now;
    s.brakeContext.holding=lightingBrakeMode==2u&&s.brakeDecision.requested;
    requested=s.brakeDecision.requested;
    // Automatic fog uses the existing single strobe owner, but never a
    // manual run's edge quota or duration. A read-only event is consumed once
    // even if no valid lamp template exists at that instant.
    const auto &autoCfg=lightingAmbientConfig;
    const bool decelFresh=diagnosticEpoch&&lightingDecelFresh(lightingAutomation.decel,now);
    const bool autoGate=lightingAutoFogOutputSupported()&&autoCfg.fogAuto&&decelFresh&&
      gearMs!=0u&&uint32_t(now-gearMs)<=500u&&gear==4u;
    const bool fogWasActive=s.strobe.fogEdges||s.strobe.fogRelease||s.strobe.fogOn;
    lightingStrobeFogTick(s.strobe,now,lightingAutoFogOutputSupported(),autoGate,lightingRearFogPermission);
    if(decelEvent&&autoGate&&(!fogWasActive||s.strobe.fogEdges))lightingStrobeStartAutoFog(s.strobe,now,autoCfg.fogAutoCount);
    // Own four-frame train yields to normal blinker work; never replace a real stalk action.
    strobeKind=lightingStrobePrepare(s.strobe,s.stalk,now,blinkerBusy,out);
    if(strobeKind){send=true;fogPrepared=strobeKind==2u;autoFogPrepared=fogPrepared&&s.strobe.fogAutomatic;}
    else if(train&&!lightingStrobeOwns249(s.strobe)&&!blinkerBusy&&s.stalk.valid&&uint32_t(now-s.stalk.ms)<=200u&&uint32_t(now-s.lastStalkAttempt)>=10u&&((s.stalk.data[1]>>4)&3u)==0u&&(s.stalk.data[2]&15u)==0u){
      send=true;out.can_id=0x249u;out.can_dlc=4;memcpy(out.data,s.stalk.data,4);
      counter=(s.stalk.counter+1u)&15u;out.data[1]=(out.data[1]&0xc0u)|0x20u|counter;
      out.data[0]=leftStalkChecksumPure(out.data,counter);s.lastStalkAttempt=now;
    }
    if(s.body.valid&&uint32_t(now-s.body.ms)<=1500u&&uint32_t(now-s.lastBodyAttempt)>=20u&&(beam||requested||s.dynSent)){
      bodySend=true;bodyOut.can_id=0x3e9u;bodyOut.can_dlc=8;memcpy(bodyOut.data,s.body.data,8);
      // Preserve the car's brake request and all unrelated bits. No beam write on stop.
      if(requested)lightingApplyDynamicBrakePure(bodyOut.data,true);
      // Preserve the received AHLB override and unrelated fields; this is
      // deliberately not an additional override or OffReason modification.
      if(beam){bodyBeam=true;lightingApplyApForcedHighBeamPure(bodyOut.data,true,false);}
      beamBodyMs=s.body.ms;memcpy(beamBodyData,s.body.data,8);
      bodyCounter=(s.body.counter+1u)&15u;bodyOut.data[6]=(bodyOut.data[6]&15u)|(bodyCounter<<4);
      bodyOut.data[7]=teslaAdditiveChecksumPure(0x3e9u,bodyOut.data);
    }
  }
  portEXIT_CRITICAL(&lightingSettingsMux);
  if(send&&fogPrepared){
    portENTER_CRITICAL(&lightingSettingsMux);
    const auto &fog=s.strobe.fog;
    const uint32_t checkNow=millis();
    const bool on=(out.data[2]&0x80u)!=0;
    bool same=s.epoch==epoch&&s.strobe.fogAutomatic==autoFogPrepared&&lightingAutoFogOutputSupported()&&
      fog.valid&&uint32_t(checkNow-fog.ms)<=1500u&&!(fog.data[2]&0x80u);
    for(uint8_t i=0;i<8&&same;++i)
      same=(i==2u?((out.data[i]^fog.data[i])&0x7fu)==0u:out.data[i]==fog.data[i]);
    if(on) same=same&&s.strobe.fogEdges&&!s.strobe.fogRelease&&
      (autoFogPrepared?(lightingAmbientConfig.fogAuto&&lightingAutomation.epoch==epoch&&
       lightingDecelFresh(lightingAutomation.decel,checkNow)):lightingRearFogPermission);
    if(!same)send=false;
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  if(send&&out.can_id==0x3c2u){
    const uint32_t checkNow=millis();
    portENTER_CRITICAL(&lightingSettingsMux);
    const auto &tpl=s.strobe.vcleft;
    const bool current=s.epoch==epoch&&lightingConfigOk&&lightingHighStrobePermission&&
      tpl.valid&&uint32_t(checkNow-tpl.ms)<=2000u&&
      (s.strobe.high.armed||s.strobe.release);
    bool bytesMatch=current;
    for(uint8_t i=0;i<8u&&bytesMatch;++i)
      bytesMatch=i==5u?((tpl.data[i]^out.data[i])&0x7fu)==0u:tpl.data[i]==out.data[i];
    if(!bytesMatch)send=false;
    portEXIT_CRITICAL(&lightingSettingsMux);
    if(send)send=bodySwitchAdmit(bodySwitchArbiter,epoch,checkNow,1u,false,out.data[0]&3u);
  }
  if(send){
    if(!strobeKind){
      const uint32_t checkNow=millis();
      const bool apNow=lightingApSnapshot(checkNow);
      portENTER_CRITICAL(&lightingSettingsMux);
      send=lightingConfigOk&&lightingPermission&&apNow&&s.epoch==epoch&&
        activeProfileHighBeamInput()==HIGH_BEAM_INPUT_STALK&&s.run.running&&
        s.train.left!=0u&&lightingApInputFresh(s,checkNow)&&!lightingStrobeOwns249(s.strobe);
      portEXIT_CRITICAL(&lightingSettingsMux);
    }
  }
  if(send){
    const esp_err_t result=p4CanSendFrame(&out);
    portENTER_CRITICAL(&lightingSettingsMux);
    if(result==ESP_OK){
      lightingTxOk++;if(strobeKind)lightingStrobeSent(s.strobe,s.stalk,strobeKind,out,now);
      else {s.stalk.counter=counter;s.stalk.sent=true;s.stalk.sentMs=now;memcpy(s.stalk.last,out.data,out.can_dlc);lightingAp1PushSentPure(s.train);}
    }else {lightingTxFail++;if(strobeKind)lightingStrobeFailed(lightingState.strobe,strobeKind,now);}
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  if(bodySend){
    const uint32_t checkNow=millis();
    const bool apNow=lightingApSnapshot(checkNow);
    const bool transportNow=!canTxAdministrativeHold&&!canUsbPassive()&&p4CanAllRunning()&&
      canTxBarrierState.epoch==epoch&&(P4_BODY!=p4CanBusB()||twaiNonSummonAdmissionOpen());
    portENTER_CRITICAL(&stateMux);
    const uint8_t finalGear=gear118Raw;const uint32_t finalGearMs=gear118Ms;
    portEXIT_CRITICAL(&stateMux);
    portENTER_CRITICAL(&nagCtxMux);
    const bool finalSpeedValid=nagCtx.vehicleSpeedValid&&uint32_t(checkNow-nagCtx.lastVehicleSpeedMs)<=500u;
    const int32_t finalSpeed=nagPartySpeedKphX100Pure(nagCtx.vehicleSpeedRaw);
    portEXIT_CRITICAL(&nagCtxMux);
    portENTER_CRITICAL(&lightingSettingsMux);
    const auto input=activeProfileHighBeamInput();
    const bool base=transportNow&&s.epoch==epoch&&lightingConfigOk&&
      s.body.valid&&lightingApButtonAge(checkNow,s.body.ms,1500u)&&
      s.body.ms==beamBodyMs&&memcmp(s.body.data,beamBodyData,8)==0;
    const bool beamStillAllowed=base&&lightingPermission&&apNow&&s.apInputKind==uint8_t(input)&&
      lightingApInputFresh(s,checkNow)&&!lightingStrobeOwns249(s.strobe)&&s.run.running;
    const auto brakeNow=lightingBrakeDecisionPure(s.brake[0],s.brake[1],checkNow,lightingBrakeMode,
      lightingBlindAmbientSupported()&&finalGearMs!=0u&&uint32_t(checkNow-finalGearMs)<=500u&&finalSpeedValid,finalGear,finalSpeed,s.brakeContext);
    if(!base||(bodyBeam&&!beamStillAllowed)||(requested!=brakeNow.requested))bodySend=false;
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  if(bodySend){
    const esp_err_t bodyResult=p4CanSendFrame(&bodyOut);
    portENTER_CRITICAL(&lightingSettingsMux);
    if(bodyResult==ESP_OK){
      lightingTxOk++;
      if(bodyBeam)s.ap3e9TxOk++;
      s.body.counter=bodyCounter;s.body.sent=true;s.body.sentMs=now;
      memcpy(s.body.last,bodyOut.data,8);
      s.lastBodyAttempt=now;s.dynSent=requested;
    }else lightingTxFail++;
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  // 氛围闪是独立帧（0x679），与爆闪/AP 不共用 out，可在同一 tick 各发一帧。
  // 不在临界区内发送，避免 p4CanSendFrame 内部持锁造成嵌套。
  if(ambSend){
    // Scoped plans are tied to a genuine OEM observation and validity window.
    // Recheck after other traffic was enqueued, before using the same-ID slot.
    portENTER_CRITICAL(&lightingSettingsMux);
    ambientSeq=s.ambZones.originalSeq;
    if(s.ambScopedPrepared){
      const uint32_t checkNow=millis(),since=checkNow-s.ambRxAnyMs;
      bool safe=lightingBlindAmbientSupported()&&s.epoch==epoch&&s.ambZones.originalSeq==s.ambZonePlan.originalSeq&&
        since>=LIGHTING_AMBIENT_FOLLOW_MIN_MS&&since<=LIGHTING_AMBIENT_FOLLOW_MAX_MS;
      safe=safe&&(s.ambZonePlan.zones&lightingZoneReadyMask(s.ambZones,checkNow))==s.ambZonePlan.zones;
      const uint8_t latest=lightingBlindRequestedZones(epoch,checkNow);
      if(s.ambZonePlan.owner==LightingAmbientOwner::None){
        // A returning warning invalidates a pending restore for those zones.
        safe=safe&&!(latest&s.ambZonePlan.zones);
      }else{
        const uint8_t allowed=s.ambZonePlan.owner==LightingAmbientOwner::Blind?latest:
          lightingScopedTurnZones(s,checkNow,latest);
        safe=safe&&(s.ambZonePlan.zones&allowed)==s.ambZonePlan.zones;
      }
      if(!safe){ambSend=false;s.ambPreparedValid=false;s.ambScopedPrepared=false;}
    }
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  if(ambSend){
    const esp_err_t ambResult=p4CanSendFrame(&ambOut);
    const uint32_t completedMs=millis();
    portENTER_CRITICAL(&lightingSettingsMux);
    if(s.epoch==epoch){
      // A zero-wait queue timeout put no frame on the bus. Replan at most
      // once on a later tick, subject to the original follow window.
      const bool sameFrame=ambientSeq==s.ambZones.originalSeq;
      const bool retry=sameFrame&&ambResult==ESP_ERR_TIMEOUT&&s.ambScopedPrepared&&
        s.ambZonePlan.owner==LightingAmbientOwner::Blind&&
        s.ambFollowSlot==LightingRuntime::FollowSlot::Open;
      if(!retry)s.ambPaceMs=completedMs;
      if(sameFrame){
        s.ambFollowSlot=retry?LightingRuntime::FollowSlot::RetryBlind:LightingRuntime::FollowSlot::Closed;
        if(ambResult==ESP_OK)s.ambCarPending=false;
      }
    }
    if(ambResult==ESP_OK){
      lightingAmbientTxOk++;
      if(s.epoch==epoch){
        if(s.ambLastValid){memcpy(s.ambPrev,s.ambLast,7);s.ambPrevValid=true;}
        s.ambLastValid=true;s.ambLastMs=completedMs;memcpy(s.ambLast,ambOut.data,7);
        if(s.ambScopedPrepared){
          // A concurrent OEM update supersedes only the zones it touched.
          lightingZoneAccept(s.ambZones,s.ambZonePlan);
          lightingAmbientSyncZoneStatus(s);
        }else if(s.ambReleasePrepared){s.ambOverride=false;s.ambApplied=false;s.ambAppliedOwner=LightingAmbientOwner::None;}
        else {s.ambApplied=true;s.ambAppliedOwner=s.ambOwner;}
      }
    }else lightingAmbientTxFail++;
    if(s.epoch==epoch)s.ambPreparedValid=false;
    portEXIT_CRITICAL(&lightingSettingsMux);
  }
  xSemaphoreGive(canTxBarrierMutex);
}
// 远光时长守护；手动后雾灯恢复原有时长保护，自动只按次数和异常退出。
// 每 5 ms 调用，放在 lightingService 之前；不动作者的提前停止保护，
// 只在作者原有停止路径之外追加一个可配置的时长上限。
static uint32_t lightingHighStartMs=0;
static bool lightingLastHighArmed=false;
static void lightingDurationGuard(uint32_t now){
  portENTER_CRITICAL(&lightingSettingsMux);
  auto &s=lightingState.strobe;
  // 远光：armed 上升沿记录起点；达到配置秒数后走作者的 stopHigh 收尾（含 release）。
  if(s.high.armed&&!lightingLastHighArmed)lightingHighStartMs=now?now:1u;
  if(!s.high.armed){lightingHighStartMs=0;lightingLastHighArmed=false;}
  else{
    lightingLastHighArmed=true;
    // highSec=0 为「手动停止」；按住档 / 按住起闪由松手停止。其余按时长自动停。
    const bool holdStopped=lightingHighTriggerEff()==LIGHTING_HIGH_TRIG_HOLD||s.highHeld;
    if(!holdStopped&&lightingHighSec!=LIGHTING_SEC_MANUAL&&lightingHighStartMs&&
       (uint32_t)(now-lightingHighStartMs)>=((uint32_t)lightingHighSec*1000u)){
      lightingStrobeStopHigh(s);lightingLastHighArmed=false;lightingHighStartMs=0;
    }
  }
  portEXIT_CRITICAL(&lightingSettingsMux);
}
static void lightingTask(void*){for(;;){lightingDurationGuard(millis());lightingService();vTaskDelay(pdMS_TO_TICKS(5));}}
