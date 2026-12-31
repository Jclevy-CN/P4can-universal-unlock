#pragma once
#include "lighting_runtime.h"

// ── 旧布尔解析（与 httpBoolArg 语义一致，严格别名）─────────────
static inline bool ffLightHttpBool(const char *name, bool &out) {
  if (!server.hasArg(name)) return false;
  const String v = server.arg(name);
  if (v == "1" || v == "true" || v == "on")  { out = true;  return true; }
  if (v == "0" || v == "false" || v == "off") { out = false; return true; }
  return false;
}

// ── 旧符号 → 作者状态 兼容映射 ─────────────────────────────────
// 这些变量是 feifan_super3can.h（q1a/q1b）与诊断 JSON 读取的。
static inline bool ffLightStrobeGet()  { return lightingHighStrobePermission; }
static inline bool ffLightRearFogGet() { return lightingRearFogPermission; }
static inline uint8_t ffLightBrakeModeGet() { return lightingBrakeMode; }

// 旧代码里 ffLightStrobe / ffLightRearFog 是「变量」，被直接读写。
// 作者模块把它们改成 lightingSettingsSave 统一写入。这里用宏把旧变量访问
// 映射到作者状态，保证 feifan_super3can.h 的 `return ffLightStrobe;` 等照常编译。
#define ffLightStrobe       lightingHighStrobePermission
#define ffLightRearFog      lightingRearFogPermission
#define ffLightBrakeMode    lightingBrakeMode

// 旧 load/task/observe 直接映射到作者实现。
static inline void ffLightLoad() { lightingSettingsLoad(); }
static inline void ffLightingObserve(uint8_t bus, uint32_t id, uint8_t dlc,
                                     const uint8_t *data, uint32_t epoch, uint32_t ms) {
  lightingObserve(bus, id, dlc, data, epoch, ms);
}
// 作者 lightingTask 与旧 ffLightingTask 都是无限循环 5 ms 任务。
static inline void ffLightingTask(void *arg) { lightingTask(arg); }

// Preserve the other lamp settings when toggling strobe.
static inline bool ffLightingSetStrobe(bool on) {
  auto c=lightingConfigSnapshot();c.high=on;return lightingConfigSave(c);
}
static inline bool ffLightStrobeOwns249() {
  portENTER_CRITICAL(&lightingSettingsMux);
  const bool owns = lightingStrobeOwns249(lightingState.strobe);
  portEXIT_CRITICAL(&lightingSettingsMux);
  return owns;
}

// ── 旧诊断 JSON：字段与「更多」页保持一致，值取自作者状态 ──────
static String ffLightingConfigJson() {
  const bool beamApActive=lightingApActive(millis());
  portENTER_CRITICAL(&lightingSettingsMux);
  const bool configOk=lightingConfigOk;
  const bool configBaseKnown=lightingConfigBaseKnown;
  const auto saved=lightingCommittedConfig;
  const bool beamRunning=lightingState.beam.running;
  const auto &beam=lightingState.beam;
  const bool beamButtonReady=beam.buttonReady,beamButtonPending=beam.buttonPending,beamButtonPressed=beam.pressed;
  const uint32_t beamButtonRx=beam.buttonRx,beamButtonGap=beam.buttonGapRejects,beamClockSkips=beam.buttonClockSkips;
  const uint8_t beamRaw=beam.buttonRaw,beamRawSeen=beam.buttonRawSeen,beamGestureResult=beam.buttonGestureResult;
  const uint32_t beamHoldMs=beam.buttonPending&&int32_t(millis()-beam.buttonDownMs)>=0?
    uint32_t(millis()-beam.buttonDownMs):beam.buttonLastHoldMs;
  const bool strobe = configOk?lightingHighStrobePermission:saved.high;
  const bool fog = configOk?lightingRearFogPermission:saved.fog;
  const uint8_t brakeMode = configOk?lightingBrakeMode:saved.brakeMode;
  const auto brakeDecision=lightingState.brakeDecision;
  const bool strobeRunning = lightingState.strobe.high.armed;
  const bool fogRunning = lightingState.strobe.fogEdges != 0u;
  const uint8_t fogEdge = lightingState.strobe.fogEdges;
  // 已按下的第一下（双击串进度）：闪动中显示「再按一下停止」，别让用户以为没反应。
  const uint8_t fogPress = lightingState.strobe.fogPressCount;
  const uint32_t txOk = lightingTxOk, txFail = lightingTxFail;
  const uint32_t hzGapMax = lightingHzGapMaxMs, hzSkips = lightingHzSkips;
  const uint32_t hzFlips = lightingHzFlips, svcBusy = lightingSvcBusy;
  const bool stalkTpl = lightingState.stalk.valid;
  // 远光爆闪的输入源：0x249 真的被拨动过才算拨杆车，否则读 0x3C2 远光按钮。
  const bool highUseButton = lightingHighUsesButton(lightingState.strobe);
  const bool highBtnFrame = lightingHighButtonReady(lightingState.strobe);
  // 无杆车注入计数：区分「手势没触发」和「发了但灯不亮」。
  const uint32_t high3c2Tx = lighting3c2Tx;
  // 氛围闪：开关/颜色/模式/状态 + 车机 0x679 模板是否收到。
  const bool ambEnabled = configOk?lightingAmbientEnabled:saved.ambient;
  const uint8_t ambPreset = configOk?lightingAmbientPreset:saved.preset, ambMode = configOk?lightingAmbientMode:saved.mode;
  const uint8_t ambHi = configOk?lightingAmbientHi:saved.hi, ambLo = configOk?lightingAmbientLo:saved.lo, ambRate = configOk?lightingAmbientRate:saved.rate;
  const uint8_t ambColor2 = configOk?lightingAmbientColor2:saved.color2;
  const uint32_t ambNow = millis();
  const bool ambActive = lightingAmbientPhaseActivePure(lightingState.ambPhase2,ambNow) ||
                         lightingAmbientPhaseActivePure(lightingState.ambPhase3,ambNow);
  const bool ambCar = lightingState.ambCarValid&&
    uint32_t(ambNow-lightingState.ambCarMs)<=LIGHTING_AMBIENT_TEMPLATE_MAX_AGE_MS;
  const auto blindParty=lightingAutomation.blind[P4_PARTY];
  const auto blindBody=lightingAutomation.blind[P4_BODY];
  const auto blindChassis=lightingAutomation.blind[P4_CHASSIS];
  const bool diagEpoch=lightingAutomation.epoch==lightingState.epoch;
  const bool blindFresh=diagEpoch&&lightingBlindFreshPure(blindParty,ambNow);
  const auto ambConfig=configOk?lightingAmbientConfig:saved;
  const auto sunlight=lightingAmbientBlindSnapshot(ambNow);
  const auto solar=lightingAutomation.solar;
  const auto blindLevel=lightingAmbientBlindLevel(sunlight,ambConfig.blindDay,ambConfig.blindNight);
  const uint8_t blindWarningZones=diagEpoch?lightingBlindZoneRequestPure(blindParty,ambNow,
    uint32_t(ambConfig.blindHoldTicks)*100u,ambConfig.blindScope,0).live:0;
  const uint8_t blindEnqueuedZones=lightingState.ambBlindAppliedZones;
  const uint8_t blindIntentZones=lightingBlindAmbientSupported()?lightingBlindRequestedZones(lightingState.epoch,ambNow):0;
  const uint8_t blindOemMatchingZones=lightingBlindOemMatchingZones(lightingState,ambNow);
  const uint8_t zoneReady=lightingZoneReadyMask(lightingState.ambZones,ambNow);
  const bool blindScopedTemplate=ambCar&&(blindWarningZones?
    (zoneReady&blindWarningZones)==blindWarningZones:
    (zoneReady&lightingBlindScopeMask(ambConfig.blindScope))!=0u);
  const uint8_t turnEnqueued=lightingZoneOwnerMask(lightingState.ambZones,LightingAmbientOwner::Turn);
  const bool scopedEngine=lightingState.ambScopedActive;
  const uint32_t zoneRelinquished=lightingState.ambZones.relinquished,zoneExpired=lightingState.ambZones.expired;
  const bool decelRateValid=diagEpoch&&lightingDecelFresh(lightingAutomation.decel,ambNow);
  const int32_t decelRate=lightingAutomation.decel.decelX10;
  const uint32_t decelEvents=lightingAutomation.decel.events;
  const uint32_t decelRejected=lightingAutomation.decel.rejected;
  const auto decelDiag=lightingAutomation.decel.diag;
  const bool autoFogRunning=lightingState.strobe.fogAutomatic&&lightingState.strobe.fogEdges!=0u;
  const auto ambOwner=lightingState.ambAppliedOwner;
  const bool ambApplied=lightingState.ambApplied;
  const bool recentOem=lightingState.ambCarValid&&uint32_t(ambNow-lightingState.ambRxAnyMs)<=240u;
  const bool ambientOemBusy=recentOem&&lightingState.ambFastIntervals>=2u;
  const bool shortSlot=recentOem&&lightingState.ambFastIntervals==1u;
  const uint32_t missed=lightingState.ambMissed, takeovers=lightingState.ambTakeovers;
  const uint32_t restores=lightingState.ambRestores, fastRuns=lightingState.ambFastRuns;
  uint32_t sideRestores[2]={lightingState.blindRestores[0],lightingState.blindRestores[1]};
  uint8_t restoreReason[2]={lightingState.blindRestoreReason[0],lightingState.blindRestoreReason[1]};
  uint8_t sideState[2]={}, warningState[2]={};uint32_t sideAge[2]={},warningAge[2]={};
  for(uint8_t side=0;side<2;++side){
    const uint8_t mask=side?LIGHTING_RIGHT_SIDE:LIGHTING_LEFT_SIDE;
    if(!diagEpoch)continue;
    const auto decision=lightingBlindDecisionPure(blindParty.sides[side],ambNow,
      uint32_t(ambConfig.blindHoldTicks)*100u);
    warningState[side]=uint8_t(decision.state);warningAge[side]=decision.ageMs;
    // Preserve legacy ownership-oriented UI state while exposing independent
    // warning phases even when no zone has been acquired.
    if(blindEnqueuedZones&mask){sideState[side]=warningState[side]?warningState[side]:4u;sideAge[side]=warningAge[side];}
  }
  const uint8_t ambCarD4 = lightingState.ambCarD4, ambBrightPeak = lightingState.ambBrightPeak;
  const uint32_t ambOk = lightingAmbientTxOk, ambFail = lightingAmbientTxFail;
  portEXIT_CRITICAL(&lightingSettingsMux);

  String j = "{";
  j += "\"configOk\":"; j += configOk ? "true" : "false";
  j += ",\"configBaseKnown\":"; j += configBaseKnown ? "true" : "false";
  j += ",\"apForcedHighBeam\":"; j += ambConfig.apBeam ? "true" : "false";
  j += ",\"apBeamRunning\":"; j += beamRunning ? "true" : "false";
  j += ",\"apBeamSupported\":"; j += lightingApSupported() ? "true" : "false";
  j += ",\"apBeamApActive\":"; j += beamApActive?"true":"false";
  j += ",\"apBeamButtonRx\":"; j += String((unsigned long)beamButtonRx);
  j += ",\"apBeamButtonRaw\":"; j += String((unsigned)beamRaw);
  j += ",\"apBeamButtonRawSeen\":"; j += String((unsigned)beamRawSeen);
  j += ",\"apBeamButtonReady\":"; j += beamButtonReady?"true":"false";
  j += ",\"apBeamButtonPending\":"; j += beamButtonPending?"true":"false";
  j += ",\"apBeamButtonPressed\":"; j += beamButtonPressed?"true":"false";
  j += ",\"apBeamButtonHoldMs\":"; j += String((unsigned long)beamHoldMs);
  j += ",\"apBeamButtonGapRejects\":"; j += String((unsigned long)beamButtonGap);
  j += ",\"apBeamButtonClockSkips\":"; j += String((unsigned long)beamClockSkips);
  j += ",\"apBeamButtonGestureResult\":"; j += String((unsigned)beamGestureResult);
  j += ",\"highBeamStrobe\":";  j += strobe ? "true" : "false";
  j += ",\"rearFogStrobe\":";   j += fog ? "true" : "false";
  j += ",\"dynamicBrakeMode\":"; j += String((unsigned)brakeMode);
  j += ",\"dynamicBrakeValid\":"; j += brakeDecision.valid ? "true" : "false";
  j += ",\"dynamicBrakeEspApplied\":"; j += brakeDecision.espApplied ? "true" : "false";
  j += ",\"dynamicBrakeIbstApplied\":"; j += brakeDecision.ibstApplied ? "true" : "false";
  j += ",\"dynamicBrakeHardTrigger\":"; j += brakeDecision.hardTrigger ? "true" : "false";
  j += ",\"dynamicBrakeRequested\":"; j += brakeDecision.requested ? "true" : "false";
  // 远光爆闪是否可用：手势与车型无关，三档全车可用。
  j += ",\"highStrobeSupported\":"; j += lightingHighStrobeSupported() ? "true" : "false";
  j += ",\"highTrigMax\":"; j += String((unsigned)LIGHTING_HIGH_TRIG_MAX);
  // 输入源：stalk = 左拨杆（0x249）；button = 方向盘远光按钮（0x3C2 MUX1 d5 bit7）。
  j += ",\"highSource\":\""; j += highUseButton ? "button" : "stalk"; j += "\"";
  // 对应模板帧是否已收到：有杆车看 0x249，无杆车看 0x3C2 MUX1，没有时先显示「等模板」。
  j += ",\"stalkFrame\":"; j += (highUseButton ? highBtnFrame : stalkTpl) ? "true" : "false";
  j += ",\"high3c2Tx\":"; j += String((unsigned long)high3c2Tx);
  j += ",\"strobeRunning\":"; j += strobeRunning ? "true" : "false";
  j += ",\"fogRunning\":"; j += fogRunning ? "true" : "false";
  j += ",\"fogEdge\":"; j += String((unsigned)fogEdge);
  j += ",\"fogPress\":"; j += String((unsigned)fogPress);
  // 爆闪时长（秒），默认 6，范围 2-15；与开关位域分开存。
  j += ",\"highSec\":"; j += String((unsigned)(configOk?lightingHighSec:saved.highSec));
  j += ",\"fogCount\":"; j += String((unsigned)((configOk?lightingFogSec:saved.fogSec)*5u));
  j += ",\"fogRemaining\":"; j += String((unsigned)((fogEdge+1u)/2u));
  j += ",\"fogSec\":"; j += String((unsigned)(configOk?lightingFogSec:saved.fogSec));
  j += ",\"secMin\":"; j += String((unsigned)LIGHTING_SEC_MIN);
  j += ",\"secMax\":"; j += String((unsigned)LIGHTING_SEC_MAX);
  // 远光触发方式：0=三连 1=按住 2=二合一。三档对车型一致，只换输入源。
  j += ",\"highTrig\":"; j += String((unsigned)(configOk?lightingHighTriggerEff():saved.highTrig));
  // 0x3C2 MUX1 是否已收到：无杆车的远光按钮只有收到它才有信号可读。
  j += ",\"pressSupported\":"; j += lightingSeenVcleftPress ? "true" : "false";
  // 后雾灯触发方式：0=旧手势 1=左滚轮双击（默认）
  j += ",\"fogTrig\":"; j += String((unsigned)(configOk?lightingFogTrigger:saved.fogTrig));
  // 远光爆闪频率：半周期毫秒，越小越快（40-250，默认 70 ≈ 7.1 Hz）
  j += ",\"highHalf\":"; j += String((unsigned)(configOk?lightingHighHalfMs:saved.half));
  j += ",\"highShare\":"; j += String((unsigned)(configOk?lightingHighShare:saved.share));
  j += ",\"halfMin\":"; j += String((unsigned)LIGHTING_HIGH_HALF_MIN_MS);
  j += ",\"halfMax\":"; j += String((unsigned)LIGHTING_HIGH_HALF_MAX_MS);
  // 频闪诊断：本次爆闪内的最大翻转间隔 / 被吞掉的半周期数 / 翻转次数。
  // gapMax 正常应≈highHalf（最多多一个 tick）；明显偏大或 skips 增长，
  // 说明 5 ms 任务被抢占或发送被拒，是「闪得不连贯」的直接证据。
  j += ",\"halfGapMax\":"; j += String((unsigned)hzGapMax);
  j += ",\"halfSkips\":"; j += String((unsigned)hzSkips);
  j += ",\"halfFlips\":"; j += String((unsigned)hzFlips);
  j += ",\"svcBusy\":"; j += String((unsigned)svcBusy);
  j += ",\"txOk\":"; j += String((unsigned)txOk);
  j += ",\"txFail\":"; j += String((unsigned)txFail);
  // 转向灯氛围闪
  j += ",\"ambientBlink\":"; j += ambEnabled ? "true" : "false";
  j += ",\"ambientPreset\":"; j += String((unsigned)ambPreset);
  j += ",\"ambientMode\":"; j += String((unsigned)ambMode);
  j += ",\"ambientHi\":"; j += String((unsigned)ambHi);
  j += ",\"ambientLo\":"; j += String((unsigned)ambLo);
  j += ",\"ambientRate\":"; j += String((unsigned)ambRate);
  j += ",\"ambientColor2\":"; j += String((unsigned)ambColor2);
  j += ",\"ambientActive\":"; j += (configOk && ambEnabled && ambActive) ? "true" : "false";
  j += ",\"ambientTemplate\":"; j += ambCar ? "true" : "false";
  j += ",\"ambientOemBusy\":"; j += ambientOemBusy ? "true" : "false";
  j += ",\"ambientOwner\":"; j += String((unsigned)(ambApplied?ambOwner:LightingAmbientOwner::None));
  j += ",\"blindAmbientSupported\":"; j += lightingBlindAmbientSupported() ? "true" : "false";
  j += ",\"blindDecoderSupported\":true";
  j += ",\"ambientShortSlot\":"; j += shortSlot?"true":"false";
  j += ",\"blindFollowMissed\":"; j += String((unsigned long)missed);
  j += ",\"blindCounterJumps\":"; j += String((unsigned long)blindParty.jumps);
  j += ",\"blindGapTolerated\":"; j += String((unsigned long)blindParty.tolerated);
  j += ",\"blindOemTakeovers\":"; j += String((unsigned long)takeovers);
  j += ",\"ambientScopedRestores\":"; j += String((unsigned long)restores);
  j += ",\"blindSideState\":[";j += String((unsigned)sideState[0]);j += ",";j += String((unsigned)sideState[1]);j += "]";
  j += ",\"blindWarningState\":[";j += String((unsigned)warningState[0]);j += ",";j += String((unsigned)warningState[1]);j += "]";
  j += ",\"blindSideAgeMs\":[";j += String((unsigned long)sideAge[0]);j += ",";j += String((unsigned long)sideAge[1]);j += "]";
  j += ",\"blindWarningAgeMs\":[";j += String((unsigned long)warningAge[0]);j += ",";j += String((unsigned long)warningAge[1]);j += "]";
  j += ",\"blindSideRestores\":[";j += String((unsigned long)sideRestores[0]);j += ",";j += String((unsigned long)sideRestores[1]);j += "]";
  j += ",\"blindRestoreReason\":[";j += String((unsigned)restoreReason[0]);j += ",";j += String((unsigned)restoreReason[1]);j += "]";
  j += ",\"blindLastFault\":";j += String((unsigned)blindParty.lastFault);
  j += ",\"blindLastFaultAgeMs\":";j += String((unsigned long)uint32_t(ambNow-blindParty.lastFaultMs));
  j += ",\"ambientFastRuns\":"; j += String((unsigned long)fastRuns);
  j += ",\"blindSignalFresh\":"; j += blindFresh ? "true" : "false";
  j += ",\"blindWarning\":"; j += (blindFresh&&lightingBlindWarningPure(blindParty,ambNow)) ? "true" : "false";
  j += ",\"blindLeft\":"; j += String((unsigned)blindParty.left);
  j += ",\"blindRight\":"; j += String((unsigned)blindParty.right);
  j += ",\"blindWarningZones\":"; j += String((unsigned)blindWarningZones);
  j += ",\"blindEnqueuedZones\":"; j += String((unsigned)blindEnqueuedZones);
  j += ",\"blindIntentZones\":"; j += String((unsigned)blindIntentZones);
  j += ",\"blindOemMatchingZones\":"; j += String((unsigned)blindOemMatchingZones);
  j += ",\"blindScopedTemplate\":"; j += blindScopedTemplate ? "true" : "false";
  j += ",\"ambientZoneEngine\":"; j += scopedEngine ? "true" : "false";
  j += ",\"ambientZoneReady\":"; j += String((unsigned)zoneReady);
  j += ",\"ambientZoneTurnEnqueued\":"; j += String((unsigned)turnEnqueued);
  j += ",\"ambientZoneRelinquished\":"; j += String((unsigned long)zoneRelinquished);
  j += ",\"ambientZoneExpired\":"; j += String((unsigned long)zoneExpired);
  j += ",\"blindPartyRx\":"; j += String((unsigned long)blindParty.frames);
  j += ",\"blindBodyRx\":"; j += String((unsigned long)blindBody.frames);
  j += ",\"blindChassisRx\":"; j += String((unsigned long)blindChassis.frames);
  j += ",\"blindRejected\":"; j += String((unsigned long)blindParty.rejected);
  j += ",\"blindChecksumOk\":"; j += blindParty.checksumOk ? "true" : "false";
  j += ",\"blindDayKnown\":"; j += sunlight.dayKnown ? "true" : "false";
  j += ",\"blindDaytime\":"; j += sunlight.dayKnown ? (sunlight.daytime ? "true" : "false") : "null";
  j += ",\"blindSolarRx\":"; j += String((unsigned long)solar.frames);
  j += ",\"blindSelectedLevel\":"; j += String((unsigned)blindLevel);
  j += ",\"fogAutoSupported\":true";
  j += ",\"fogAutoOutputSupported\":"; j += lightingAutoFogOutputSupported() ? "true" : "false";
  j += ",\"fogAutoRunning\":"; j += autoFogRunning ? "true" : "false";
  j += ",\"fogAutoRateValid\":"; j += decelRateValid ? "true" : "false";
  // Separate magnitude and sign to preserve the exact signed fixed-point value
  // without relying on overloaded Arduino String constructors in host tests.
  j += ",\"fogAutoDecelX10\":"; if(decelRate<0)j += "-"; j += String((unsigned)(decelRate<0?-decelRate:decelRate));
  j += ",\"fogAutoEvents\":"; j += String((unsigned long)decelEvents);
  j += ",\"fogAutoRejected\":"; j += String((unsigned long)decelRejected);
  // Legacy total includes unavailable and negative samples, both excluded from abnormal().
  j += ",\"fogAutoAbnormalSamples\":"; j += String((unsigned long)decelDiag.abnormal());
  j += ",\"fogAutoUnavailableSamples\":"; j += String((unsigned long)decelDiag.unavailable());
  j += ",\"fogAutoDiagnostic\":{\"accelRx\":"; j += String((unsigned long)decelDiag.accelRx);
  j += ",\"nonDrive\":"; j += String((unsigned long)decelDiag.nonDrive);
  j += ",\"accelDuplicate\":"; j += String((unsigned long)decelDiag.accelDuplicate);
  j += ",\"lastReason\":\""; j += lightingDecelReasonName(decelDiag.lastReason); j += "\"";
  j += ",\"lastAgeMs\":";
  if(decelDiag.lastReason==LightingDecelReject::Count)j += "null";
  else j += String((unsigned long)uint32_t(ambNow-decelDiag.lastRejectMs));
  j += ",\"lastAbnormalReason\":\""; j += lightingDecelReasonName(decelDiag.lastAbnormalReason); j += "\"";
  j += ",\"lastAbnormalAgeMs\":";
  if(decelDiag.lastAbnormalReason==LightingDecelReject::Count)j += "null";
  else j += String((unsigned long)uint32_t(ambNow-decelDiag.lastAbnormalMs));
  j += ",\"lastUnavailableReason\":\""; j += lightingDecelReasonName(decelDiag.lastUnavailableReason); j += "\"";
  j += ",\"lastUnavailableAgeMs\":";
  if(decelDiag.lastUnavailableReason==LightingDecelReject::Count)j += "null";
  else j += String((unsigned long)uint32_t(ambNow-decelDiag.lastUnavailableMs));
  for(uint8_t i=0;i<LIGHTING_DECEL_REASON_COUNT;++i){
    j += ",\""; j += lightingDecelReasonName(LightingDecelReject(i)); j += "\":";
    j += String((unsigned long)decelDiag.rejectedByReason[i]);
  }
  j += "}";
  j += ",\"fogAuto\":"; j += ambConfig.fogAuto ? "true" : "false";
  j += ",\"fogDecelX10\":"; j += String((unsigned)ambConfig.fogDecelX10);
  j += ",\"fogWindow\":"; j += String((unsigned)ambConfig.fogWindow);
  j += ",\"fogAutoCount\":"; j += String((unsigned)ambConfig.fogAutoCount);
  j += ",\"fogAutoSec\":"; j += String((unsigned)((ambConfig.fogAutoCount+4u)/5u));
  j += ",\"fogCooldown\":"; j += String((unsigned)ambConfig.fogCooldown);
  j += ",\"blind\":"; j += ambConfig.blind ? "true" : "false";
  j += ",\"blindColor\":"; j += String((unsigned)ambConfig.blindColor);
  j += ",\"blindDay\":"; j += String((unsigned)ambConfig.blindDay);
  j += ",\"blindNight\":"; j += String((unsigned)ambConfig.blindNight);
  j += ",\"blindScope\":"; j += String((unsigned)ambConfig.blindScope);
  j += ",\"blindClearTicks\":"; j += String((unsigned)ambConfig.blindClearTicks);
  j += ",\"blindHoldTicks\":"; j += String((unsigned)ambConfig.blindHoldTicks);
  // Bounds for a single field update, derived from the same saved values
  // and constants used by the firmware validator. Multi-field API writes
  // still validate their final candidate atomically.
  j += ",\"limits\":{";
  j += "\"blindClearMin\":"; j += String((unsigned)BLIND_CLEAR_MIN);
  j += "\"blindClearMax\":"; j += String((unsigned)(ambConfig.blindHoldTicks<BLIND_CLEAR_MAX?ambConfig.blindHoldTicks:BLIND_CLEAR_MAX));
  j += ",\"blindHoldMin\":"; j += String((unsigned)((ambConfig.blindClearTicks>BLIND_HOLD_MIN?ambConfig.blindClearTicks:BLIND_HOLD_MIN)));
  j += ",\"blindHoldMax\":"; j += String((unsigned)BLIND_HOLD_MAX);
  j += ",\"ambientHiMin\":"; j += String((unsigned)(ambLo+1u>AMBIENT_HI_MIN?ambLo+1u:AMBIENT_HI_MIN));
  j += ",\"ambientLoMax\":"; j += String((unsigned)(ambHi-1u<AMBIENT_LO_MAX?ambHi-1u:AMBIENT_LO_MAX));
  j += "}";
  // 亮度诊断：车机当前 d4 / 车机用过的最大 d4。用来判断「暗」是我们写错值还是车机覆盖。
  j += ",\"ambientCarD4\":"; j += String((unsigned)ambCarD4);
  j += ",\"ambientBrightPeak\":"; j += String((unsigned)ambBrightPeak);
  j += ",\"ambientTxOk\":"; j += String((unsigned)ambOk);
  j += ",\"ambientTxFail\":"; j += String((unsigned)ambFail);
  j += "}";
  return j;
}

// ── HTTP：保留旧处理函数名，逻辑对齐作者 lighting_web.h ─────────
static void httpFfLightingStats() {
  server.send(200, "application/json", "{\"ok\":true," +
              ffLightingConfigJson().substring(1));
}

static long ffLightStrictDecimal(const String &value){
  if(!value.length()||value.length()>3)return -1;
  long n=0;for(size_t i=0;i<value.length();++i){const char c=value[i];if(c<'0'||c>'9')return -1;n=n*10+c-'0';}
  return n;
}
static void httpFfLightingUpdate() {
  // Cached older pages must not appear to change a retired speed gate.
  if(server.hasArg("fogMinKph")){server.send(400,"application/json","{\"error\":\"speed-gate-removed\"}");return;}
  const auto base=lightingConfigSnapshot();
  bool highStrobe=base.high,rearFog=base.fog,ambEnabled=base.ambient;
  uint8_t mode=base.brakeMode,ambPreset=base.preset,ambMode=base.mode,
      ambHi=base.hi,ambLo=base.lo,ambRate=base.rate,ambColor2=base.color2;
  // 氛围闪：开关 / 颜色预设(1-7) / 模式(兼容) / 呼吸三参数，可与其它参数一起传。
  const bool hasAmbBlink = server.hasArg("ambientBlink");
  const bool hasAmbPreset = server.hasArg("ambientPreset");
  const bool hasAmbMode = server.hasArg("ambientMode");
  const bool hasAmbHi = server.hasArg("ambientHi");
  const bool hasAmbLo = server.hasArg("ambientLo");
  const bool hasAmbRate = server.hasArg("ambientRate");
  const bool hasAmbColor2 = server.hasArg("ambientColor2");
  if (hasAmbBlink && !ffLightHttpBool("ambientBlink", ambEnabled)) {
    server.send(400, "application/json", "{\"error\":\"invalid-ambient-blink\"}"); return;
  }
  if (hasAmbPreset) {
    const String v = server.arg("ambientPreset");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < 1 || n > (long)LIGHTING_AMBIENT_PRESET_COUNT) {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-preset\"}"); return;
    }
    ambPreset = (uint8_t)n;
  }
  if (hasAmbMode) {
    const String v = server.arg("ambientMode");
    if (v != "0" && v != "1") {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-mode\"}"); return;
    }
    ambMode = (uint8_t)v.toInt();
  }
  // 呼吸三参数：最亮 32-255 / 熄灭 0-128 / 频率 50-200（%）。
  if (hasAmbHi) {
    const String v = server.arg("ambientHi");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < AMBIENT_HI_MIN || n > 255) {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-hi\"}"); return;
    }
    ambHi = (uint8_t)n;
  }
  if (hasAmbLo) {
    const String v = server.arg("ambientLo");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < 0 || n > AMBIENT_LO_MAX) {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-lo\"}"); return;
    }
    ambLo = (uint8_t)n;
  }
  if (hasAmbRate) {
    const String v = server.arg("ambientRate");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < (long)LIGHTING_AMBIENT_RATE_MIN || n > (long)LIGHTING_AMBIENT_RATE_MAX) {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-rate\"}"); return;
    }
    ambRate = (uint8_t)n;
  }
  if (hasAmbColor2) {
    const String v = server.arg("ambientColor2");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < 0 || n > (long)LIGHTING_AMBIENT_PRESET_COUNT) {
      server.send(400, "application/json", "{\"error\":\"invalid-ambient-color2\"}"); return;
    }
    ambColor2 = (uint8_t)n;
  }

  // 远光和手动后雾灯时长；自动后雾灯次数独立。
  const bool hasSec = server.hasArg("highSec") || server.hasArg("fogCount") || server.hasArg("fogSec") || server.hasArg("fogAutoSec");
  // 远光触发方式：0=三连 1=按住 2=二合一
  bool hasHighTrig = server.hasArg("highTrig");
  uint8_t reqHighTrig = base.highTrig;
  if (hasHighTrig) {
    const String v = server.arg("highTrig");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < 0 || n > (long)LIGHTING_HIGH_TRIG_MAX) {
      server.send(400, "application/json", "{\"error\":\"invalid-high-trig\"}"); return;
    }
    reqHighTrig = (uint8_t)n;
  }
  // 后雾灯触发方式（二选一）：0=旧手势 1=左滚轮双击
  const bool hasFogTrig = server.hasArg("fogTrig");
  uint8_t reqFogTrig = base.fogTrig;
  if (hasFogTrig) {
    const String v = server.arg("fogTrig");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < 0 || n > 1) {
      server.send(400, "application/json", "{\"error\":\"invalid-fog-trig\"}"); return;
    }
    reqFogTrig = (uint8_t)n;
  }
  // 远光爆闪频率：半周期毫秒，40-250，越小越快。
  const bool hasShare = server.hasArg("highShare");
  uint8_t reqShare = base.share;
  if(hasShare){
    const String value=server.arg("highShare");
    if(value.length()!=2||value[0]<'0'||value[0]>'9'||value[1]<'0'||value[1]>'9'||value.toInt()<20||value.toInt()>80){
      server.send(400,"application/json","{\"error\":\"invalid-high-share\"}"); return;
    }
    reqShare=(uint8_t)value.toInt();
  }
  const bool hasHalf = server.hasArg("highHalf");
  uint32_t reqHalf = base.half;
  if (hasHalf) {
    const String v = server.arg("highHalf");
    const long n = ffLightStrictDecimal(v);
    if (v.length() == 0 || n < (long)LIGHTING_HIGH_HALF_MIN_MS || n > (long)LIGHTING_HIGH_HALF_MAX_MS) {
      server.send(400, "application/json", "{\"error\":\"invalid-high-half\"}"); return;
    }
    reqHalf = (uint32_t)n;
  }
  uint8_t reqHighSec = base.highSec, reqFogSec = base.fogSec;
  if (server.hasArg("highSec")) {
    const String v = server.arg("highSec");
    const long n = ffLightStrictDecimal(v);
    // 0 = 手动停止（无限闪），2-15 秒。
    if (v.length() == 0 || (n != LIGHTING_SEC_MANUAL && (n < LIGHTING_SEC_MIN || n > LIGHTING_SEC_MAX))) {
      server.send(400, "application/json", "{\"error\":\"invalid-high-sec\"}"); return;
    }
    reqHighSec = (uint8_t)n;
  }
  if(server.hasArg("fogSec")){
    const long n=ffLightStrictDecimal(server.arg("fogSec"));
    if(server.hasArg("fogCount")||n<2||n>15){server.send(400,"application/json","{\"error\":\"invalid-fog-sec\"}");return;}
    reqFogSec=uint8_t(n);
  }
  // Cached 4.9 dashboards can still submit an exactly representable count.
  if(server.hasArg("fogCount")){
    const long n=ffLightStrictDecimal(server.arg("fogCount"));
    if(n<10||n>75||n%5){server.send(400,"application/json","{\"error\":\"invalid-fog-count\"}");return;}
    reqFogSec=uint8_t(n/5);
  }
  bool hasNewAmbient=false;
  for(const char *key:{"blind","blindScope","blindColor","blindDay","blindNight","blindClearTicks","blindHoldTicks","fogAuto","fogDecelX10","fogWindow","fogAutoCount","fogCooldown"})
    if(server.hasArg(key))hasNewAmbient=true;
  if (!server.hasArg("apForcedHighBeam") && !hasNewAmbient && !server.hasArg("highBeamStrobe")
      && !server.hasArg("rearFogStrobe") && !server.hasArg("dynamicBrakeMode")
      && !hasSec && !hasHighTrig && !hasFogTrig && !hasHalf && !hasShare
      && !hasAmbBlink && !hasAmbPreset && !hasAmbMode
      && !hasAmbHi && !hasAmbLo && !hasAmbRate && !hasAmbColor2) {
    server.send(400, "application/json", "{\"error\":\"no-setting\"}"); return;
  }
  if (server.hasArg("highBeamStrobe") && !ffLightHttpBool("highBeamStrobe", highStrobe)) {
    server.send(400, "application/json", "{\"error\":\"invalid-strobe\"}"); return;
  }
  if (server.hasArg("rearFogStrobe") && !ffLightHttpBool("rearFogStrobe", rearFog)) {
    server.send(400, "application/json", "{\"error\":\"invalid-fog\"}"); return;
  }
  if (server.hasArg("dynamicBrakeMode")) {
    const String v = server.arg("dynamicBrakeMode");
    if (v != "0" && v != "1" && v != "2") {
      server.send(400, "application/json", "{\"error\":\"invalid-brake-mode\"}"); return;
    }
    mode = (uint8_t)v.toInt();
  }
  LightingConfig next=base;
  if(server.hasArg("apForcedHighBeam")){
    bool enable=false;
    if(!ffLightHttpBool("apForcedHighBeam",enable)){
      server.send(400,"application/json","{\"error\":\"invalid-ap-beam\"}");return;
    }
    if(enable&&!lightingApSupported()){
      server.send(409,"application/json","{\"error\":\"unsupported-ap-beam\"}");return;
    }
    next.apBeam=enable;
  }
  next.high=highStrobe;next.fog=rearFog;next.brakeMode=mode;
  next.highSec=reqHighSec;next.fogSec=reqFogSec;next.highTrig=reqHighTrig;next.fogTrig=reqFogTrig;
  next.share=reqShare;next.half=(uint8_t)reqHalf;
  next.ambient=ambEnabled;next.preset=ambPreset;next.mode=ambMode;
  next.hi=ambHi;next.lo=ambLo;next.rate=ambRate;next.color2=ambColor2;
  // New ambient settings share the canonical transaction, never a separate
  // partially written key. Strict decimal parser rejects trailing garbage.
  struct AmbientField {const char *name;uint8_t *value;uint8_t min,max;};
  AmbientField fields[]={
    {"blindColor",&next.blindColor,1,7},{"blindDay",&next.blindDay,0,100},
    {"blindNight",&next.blindNight,0,100},{"blindScope",&next.blindScope,0,BLIND_FULL_SIDE},
    {"blindClearTicks",&next.blindClearTicks,BLIND_CLEAR_MIN,BLIND_CLEAR_MAX},{"blindHoldTicks",&next.blindHoldTicks,BLIND_HOLD_MIN,BLIND_HOLD_MAX},
    {"fogDecelX10",&next.fogDecelX10,FOG_MIN_DECEL_X10,80},
    {"fogWindow",&next.fogWindow,FOG_MIN_WINDOW,8},{"fogAutoCount",&next.fogAutoCount,1,LIGHTING_FOG_AUTO_MAX_COUNT},{"fogCooldown",&next.fogCooldown,1,60}};
  for(const auto &f:fields)if(server.hasArg(f.name)){
    const long n=ffLightStrictDecimal(server.arg(f.name));
    if(n<f.min||n>f.max){server.send(400,"application/json","{\"error\":\"invalid-ambient-setting\"}");return;}
    *f.value=uint8_t(n);
  }
  if(server.hasArg("fogAutoSec")){
    const long n=ffLightStrictDecimal(server.arg("fogAutoSec"));
    if(server.hasArg("fogAutoCount")||n<2||n>6){server.send(400,"application/json","{\"error\":\"invalid-fog-auto-sec\"}");return;}
    next.fogAutoCount=uint8_t(n*5);
  }
  struct AmbientToggle {const char *name;uint8_t *value;};
  AmbientToggle toggles[]={{"blind",&next.blind},{"fogAuto",&next.fogAuto}};
  for(const auto &t:toggles)if(server.hasArg(t.name)){
    bool value=false;
    if(!ffLightHttpBool(t.name,value)){server.send(400,"application/json","{\"error\":\"invalid-ambient-toggle\"}");return;}
    *t.value=value;
  }
  if(server.hasArg("blind")&&next.blind&&!lightingBlindAmbientSupported()){server.send(409,"application/json","{\"error\":\"blind-output-unsupported\"}");return;}
  if(server.hasArg("fogAuto")&&next.fogAuto&&!lightingAutoFogOutputSupported()){server.send(409,"application/json","{\"error\":\"fog-output-unsupported\"}");return;}
  if(!lightingBlindTimingValid(next)){server.send(400,"application/json","{\"error\":\"invalid-blind-timing\"}");return;}
  if(next.hi<=next.lo){server.send(400,"application/json","{\"error\":\"invalid-ambient-brightness\"}");return;}
  if(!lightingConfigValid(next)){server.send(400,"application/json","{\"error\":\"invalid-config\"}");return;}
  if(!lightingConfigSave(next)){server.send(503,"application/json","{\"error\":\"save-failed-or-busy\"}");return;}
  httpFfLightingStats();
}
