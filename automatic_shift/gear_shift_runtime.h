#pragma once
#include "../config_transaction.h"
#include "gear_shift_lite.h"
#include "gear_hint_display_runtime.h"
// Application provides the native three-controller CAN transport.

// Manual stalk yield: after a real 0x229 edge, give the driver's request the
// bus for a bounded window before SmartShift resumes emitting 0x229/0x678.
static constexpr uint32_t kGearStalkYieldMs = 8000u;
// Single CAN-A reader. Track real driver requests without the removed EAP task.
static inline void gearShiftObserveStalk(const uint8_t *data, uint32_t now) {
  static uint8_t lastRequest = 0;
  const uint8_t code = (data[1] >> 4) & 7u;
  const uint8_t request = code ? code : ((data[2] & 1u) ? 3u : 0u);
  if (request && request != lastRequest)
    gearStalkActionMs = now ? now : 1u;
  lastRequest = request;
}

static inline bool gearStalkYieldActive() {
  const uint32_t seen = gearStalkActionMs;
  if (seen == 0u) return false;
  return static_cast<uint32_t>(millis() - seen) < kGearStalkYieldMs;
}

// Order: TX barrier -> observer mux -> execution mux, also used during recovery.
struct GearShiftBarrierGuard {
 bool held;
 explicit GearShiftBarrierGuard(uint32_t wait=0):held(canTxBarrierMutex&&xSemaphoreTake(canTxBarrierMutex,wait)==pdTRUE){}
 ~GearShiftBarrierGuard(){if(held)xSemaphoreGive(canTxBarrierMutex);}
};
static gearshift::Config gearShiftConfig;
static gearshift::LiteExecutionEngine gearShiftEngine;
static portMUX_TYPE gearShiftMux = portMUX_INITIALIZER_UNLOCKED;
static bool gearShiftConfigReadOk = true;
static bool gearShiftConfigWriteOk = true;
static int32_t gearShiftLastTxResult = 0;
static uint32_t gearShiftLastTxMs = 0;
static gearshift::Deny gearShiftLastDeny = gearshift::Deny::Disabled;
static gearshift::SafetyInputs gearShiftLastSafety;
static gearshift::Decision gearShiftLastDecision;
static uint32_t gearShiftServiceCount = 0;
static gearshift::BrakeEpochTracker gearShiftBrakeEpochTracker;
static gearhintv12live::PrearmTracker gearShiftPrearmTracker;
static gearhintv12live::BrakeSteeringTracker gearShiftBrakeSteeringTracker;
static gearhintv12live::RadarSteeringTracker gearShiftRadarSteeringTracker;
static gearhintv12live::PrearmResult gearShiftLastPrearm;
static uint32_t gearShiftLastPrearmMs = 0;
static gearhintv12live::Inputs gearShiftLastInputs;
// Journal also while execution is OFF (display-only), so a drive can be
// diagnosed without enabling CAN output.
static bool gearShiftDiagWhenDisabled = true;

// Unlock-more steering-wheel controls. Observer values are raw MUX1 ticks;
// these helpers add edge detection, authorization retention and debouncing.
static int8_t gearScrollLastLeft = 0;
static int8_t gearScrollLastRight = 0;
static bool gearScrollPrimed = false;
static bool gearScrollAuthorized = false;
static uint32_t gearScrollLastEdgeMs = 0;
static uint8_t gearScrollLastAction = 0;

static inline void gearShiftScrollReset() {
  gearScrollLastLeft = 0;
  gearScrollLastRight = 0;
  gearScrollPrimed = false;
  gearScrollAuthorized = false;
  gearScrollLastEdgeMs = 0;
  gearScrollLastAction = 0;
}

static inline bool gearShiftScrollRequest(const gearshift::Config &cfg,
                                          const gearhintv12live::Observer &obs,
                                          const gearshift::SafetyInputs &safety,
                                          uint32_t now,
                                          gearshift::Decision &out) {
  if (!cfg.scrollEnabled || !obs.scrollSeen) return false;
  if (static_cast<uint32_t>(now - obs.scrollMs) >= 400u) {
    gearScrollPrimed = false;
    return false;
  }
  const int8_t left = obs.scrollLeft;
  const int8_t right = obs.scrollRight;
  const bool leftEdge = gearScrollPrimed && left != 0 && left != gearScrollLastLeft;
  const bool rightEdge = gearScrollPrimed && right != 0 && right != gearScrollLastRight;
  gearScrollLastLeft = left;
  gearScrollLastRight = right;
  if (!gearScrollPrimed) {
    gearScrollPrimed = true;
    return false;
  }
  if ((!leftEdge && !rightEdge) ||
      static_cast<uint32_t>(now - gearScrollLastEdgeMs) < 150u) return false;
  gearScrollLastEdgeMs = now;
  const uint8_t action = leftEdge ? (left > 0 ? cfg.scrollLP : cfg.scrollLN)
                                  : (right > 0 ? cfg.scrollRP : cfg.scrollRN);
  gearScrollLastAction = action;
  const gearshift::Target target = gearshift::scrollActionTarget(
      static_cast<gearshift::ScrollAction>(action), safety.gear);
  if (target == gearshift::Target::None) return false;
  const bool brakeDown = safety.driverBrake == 2;
  const bool heldAuth = cfg.scrollBrakeAuth && gearScrollAuthorized;
  if (!cfg.brakeBypass && !brakeDown && !heldAuth) return false;
  out.valid = true;
  out.target = target;
  out.source = "SCROLL";
  out.authorizeDuringBrakeHold = true;
  out.scrollAuthorized = !cfg.brakeBypass && !brakeDown && heldAuth;
  return true;
}

static constexpr uint32_t kPressParkHoldMs = 600;
static constexpr uint32_t kPressParkZeroMs = 400;
static constexpr uint32_t kPressParkLockMs = 1500;
static uint32_t gearPressParkDownMs = 0;
static uint32_t gearPressParkLastMs = 0;
static uint32_t gearPressParkZeroSince = 0;
static bool gearPressParkDown = false;
static bool gearPressParkFired = false;
static bool gearPressParkZeroSeen = false;

static inline void gearShiftPressParkReset() {
  gearPressParkDownMs = 0;
  gearPressParkLastMs = 0;
  gearPressParkZeroSince = 0;
  gearPressParkDown = false;
  gearPressParkFired = false;
  gearPressParkZeroSeen = false;
}

static inline bool gearShiftPressParkRequest(const gearshift::Config &cfg,
                                             const gearhintv12live::Observer &obs,
                                             const gearshift::SafetyInputs &safety,
                                             uint32_t now,
                                             gearshift::Decision &out) {
  if (cfg.pressParkMode == 0 || !obs.rightPressSeen) return false;
  if (static_cast<uint32_t>(now - obs.rightPressMs) >= 400u) {
    gearPressParkDown = false;
    gearPressParkFired = false;
    return false;
  }
  const int speed = safety.speedCentiKph < 0 ? -safety.speedCentiKph : safety.speedCentiKph;
  if (safety.speedValid && speed <= 10) {
    if (!gearPressParkZeroSeen) {
      gearPressParkZeroSeen = true;
      gearPressParkZeroSince = now;
    }
  } else {
    gearPressParkZeroSeen = false;
  }
  const bool pressed = obs.rightPress == 2u;
  if (!pressed) {
    gearPressParkDown = false;
    gearPressParkDownMs = 0;
    gearPressParkFired = false;
    return false;
  }
  if (safety.gear == 1) {
    gearPressParkDown = true;
    gearPressParkDownMs = now;
    gearPressParkFired = true;
    return false;
  }
  if (!gearPressParkZeroSeen ||
      static_cast<uint32_t>(now - gearPressParkZeroSince) < kPressParkZeroMs)
    return false;
  if (!gearPressParkDown) {
    gearPressParkDown = true;
    gearPressParkDownMs = now;
    gearPressParkFired = false;
  }
  if (gearPressParkFired) return false;
  if (gearPressParkLastMs &&
      static_cast<uint32_t>(now - gearPressParkLastMs) < kPressParkLockMs)
    return false;
  const bool fire = cfg.pressParkMode == 1u ||
      static_cast<uint32_t>(now - gearPressParkDownMs) >= kPressParkHoldMs;
  if (!fire) return false;
  gearPressParkFired = true;
  gearPressParkLastMs = now;
  out.valid = true;
  out.target = gearshift::Target::Park;
  out.source = "PRESS";
  out.authorizeDuringBrakeHold = true;
  out.pressAuthorized = true;
  return true;
}

// Bounds only how long contradictory left/right samples may persist.
// A fresh OFF report while the pedal is held is not a conflict.
static constexpr uint32_t kParkLampConflictMs = 300;
struct ParkBrakeLightSync {
  uint32_t conflictStartMs = 0;
  uint32_t activeEpoch = 0;
  uint32_t pressStartMs = 0;
  int initialLamp = -1;
  bool armed = false;
  bool fired = false;
  bool requirePair = false;
  bool conflicting = false;
  void reset() {
    conflictStartMs = 0; activeEpoch = 0; pressStartMs = 0; initialLamp = -1;
    armed = false; fired = false; requirePair = false; conflicting = false;
  }
};
static ParkBrakeLightSync gearShiftParkBrakeSync;

static inline bool gearShiftDeserializeConfig(const uint8_t *in, size_t length, gearshift::Config &c) {
  return gearshift::deserializeConfig(in, length, c);
}
static inline bool gearShiftProfileSupported() {
  return !vehicleProfileSetupMode && !vehicleProfileNvsError &&
      !activeProfileIsYl() && activeCanAIsBody() && activeCanBIsChassis();
}
static inline bool gearShiftConfiguredSpeedSupported(const gearshift::Config &cfg) {
  return gearShiftProfileSupported() && gearShiftSpeedBusSupported(activeProfileIsYl(), cfg.speedBus);
}
static inline bool gearShiftProtocolSupported(bool juniper, gearshift::Protocol protocol) {
  return protocol == gearshift::Protocol::Auto ||
      protocol == gearShiftEffectiveProtocol(juniper, protocol);
}
static constexpr configtxn::Keys gearShiftLegacyKeys{"ssCfgA","ssCfgB","ssCfgCommit"};
// A separate record keeps pre-rollback preferences but requires fresh consent.
static constexpr configtxn::Keys gearShiftConfigKeys{"ss2CfgA","ss2CfgB","ss2CfgCommit"};
static inline void gearShiftConfigLoad() {
  gearshift::Config loaded;
  uint8_t bytes[gearshift::kConfigV6Size]={}; size_t length=0;
  auto status=configtxn::load("features",gearShiftConfigKeys,bytes,sizeof(bytes),length);
  const bool currentRecord=status==configtxn::Result::Valid;
  if(status==configtxn::Result::Missing)
    status=configtxn::load("features",gearShiftLegacyKeys,bytes,sizeof(bytes),length);
  bool present=status!=configtxn::Result::Missing;
  gearShiftConfigReadOk=status==configtxn::Result::Valid && gearShiftDeserializeConfig(bytes,length,loaded);
  if (status==configtxn::Result::Missing) {
    auto legacyRead=[&](const char *ns,const char *key){
      ConfigReadPreferences p;if(!p.begin(ns,true))return false;
      present=p.isKey(key);
      if(!configReadHealthy(p))return false;
      if(!present)return true;
      length=p.getBytesLength(key);
      return length>=16&&length<=sizeof(bytes)&&p.getBytes(key,bytes,length)==length&&
          configReadHealthy(p)&&gearShiftDeserializeConfig(bytes,length,loaded);
    };
    gearShiftConfigReadOk=legacyRead("features","autoShiftCfg");
    if(gearShiftConfigReadOk&&!present)gearShiftConfigReadOk=legacyRead("gearshift","cfg_v1");
    if(!present&&gearShiftConfigReadOk)loaded.speedBus=gearShiftExpectedSpeedBus(activeProfileIsYl());
  }
  if(!gearShiftConfigReadOk)loaded={};
  // Restore only the stored user permission from a valid compatible record.
  // CAN observations, the brake epoch and pending actions are never persisted.
  // Do not restore permission from a legacy configuration relying on a
  // removed brake bypass or from an unsupported profile/protocol/speed bus.
  loaded.enabled=present && gearShiftConfigReadOk && loaded.enabled && currentRecord &&
      !loaded.brakeBypass && gearShiftConfiguredSpeedSupported(loaded) &&
      gearShiftProtocolSupported(activeVehicleProfile == VEHICLE_MODEL_Y_JUNIPER,loaded.protocol);
  loaded.brakeBypass=false;
  portENTER_CRITICAL(&gearShiftMux);
  gearShiftConfig=loaded;
  if(!gearShiftConfigReadOk)gearShiftEngine.reset();
  portEXIT_CRITICAL(&gearShiftMux);
}
static inline bool gearShiftConfigSave(const gearshift::Config &candidate) {
  if (!gearshift::configValid(candidate)||candidate.brakeBypass) return false;
  GearShiftBarrierGuard barrier(pdMS_TO_TICKS(100));if(!barrier.held)return false;
  if (candidate.enabled && !gearShiftConfiguredSpeedSupported(candidate)) return false;
  uint8_t expected[gearshift::kConfigV6Size] = {};
  const size_t length = gearshift::serializeConfig(candidate, expected);
  const bool ok=configtxn::save("features",gearShiftConfigKeys,expected,length);
  gearShiftConfigWriteOk=ok;
  if(!ok){
    portENTER_CRITICAL(&gearShiftMux);
    gearShiftConfig.enabled=false;gearShiftEngine.cancelPending(millis());
    gearShiftParkBrakeSync.reset();gearShiftPrearmTracker.reset();
    gearShiftScrollReset();gearShiftPressParkReset();
    portEXIT_CRITICAL(&gearShiftMux);return false;
  }
  gearShiftConfigReadOk = true;
  portENTER_CRITICAL(&gearShiftMux);
  uint8_t previous[gearshift::kConfigV6Size] = {};
  gearshift::serializeConfig(gearShiftConfig, previous);
  // Any execution or wheel-control setting change invalidates the current
  // candidate; diagnostic-only reads do not call this path.
  if (memcmp(previous + 1, expected + 1, length - 1) != 0) {
    gearShiftEngine.cancelPending(millis());
    gearShiftPrearmTracker.reset();
    gearShiftBrakeSteeringTracker.reset();
    gearShiftRadarSteeringTracker.reset();
    gearShiftLastPrearm = {};
    gearShiftScrollReset();
    gearShiftPressParkReset();
    gearShiftParkBrakeSync.reset();
  }
  gearShiftConfig = candidate;
  // Do not clear ExecutionEngine here: disable/re-enable must not bypass the
  // one-request-per-brake-press interlock.
  portEXIT_CRITICAL(&gearShiftMux);
  return true;
}
static inline gearshift::Config gearShiftConfigSnapshot() {
  gearshift::Config out;
  portENTER_CRITICAL(&gearShiftMux);
  out = gearShiftConfig;
  portEXIT_CRITICAL(&gearShiftMux);
  return out;
}

static inline gearshift::SafetyInputs gearShiftSafetyFromInputs(
    const gearhintv12live::Inputs &in, uint32_t now,
    bool brakeApplyRequired) {
  gearshift::SafetyInputs out;
  out.gear = in.gear;
  out.driverBrake = in.driverBrake;
  out.brakeApply = in.brakeApply;
  out.brakeLamp = in.brakeLamp;
  out.accelerator = in.accelRaw;
  out.speedCentiKph = in.speedCentiKph;
  const auto &speed = in.tracks[gearhintv12live::Speed];
  out.speedValid = speed.seen && speed.valid &&
      static_cast<uint32_t>(now - speed.frame.observedMs) < gearhintv12live::kFreshMs &&
      gearhintv12live::speedRaw(speed.frame.data) != 4095;
  out.leftFront = in.leftFront;
  out.leftRear = in.leftRear;
  out.rightFront = in.rightFront;
  out.rightRear = in.rightRear;
  out.trunk = in.trunk;
  out.buckle = in.buckle;
  out.brakeApplyRequired = brakeApplyRequired;
  // Stale cached values must never satisfy final execution authorization.
  if (!gearhintv12live::freshTrack(in.tracks[gearhintv12live::Gear], now))
    out.gear = out.accelerator = -1;
  if (!gearhintv12live::freshTrack(in.tracks[gearhintv12live::Brake], now))
    out.driverBrake = out.brakeApply = out.brakeLamp = -1;
  if (!gearhintv12live::freshTrack(in.tracks[gearhintv12live::LeftDoors], now))
    out.leftFront = out.leftRear = -1;
  if (!gearhintv12live::freshTrack(in.tracks[gearhintv12live::RightDoors], now))
    out.rightFront = out.rightRear = out.trunk = -1;
  if (!gearhintv12live::freshTrack(in.tracks[gearhintv12live::Buckle], now)) out.buckle = -1;
  return out;
}
// Caller holds gearShiftMux. Age the service snapshot rather than renewing a
// candidate's TTL every time an HTTP request reads the cached result.
static inline gearhintv12live::PrearmResult gearShiftPrearmSnapshot(uint32_t now) {
  auto out = gearShiftLastPrearm;
  const uint32_t age = now - gearShiftLastPrearmMs;
  if (out.remainingMs && out.remainingMs <= age) {
    out.ready = false; out.candidate = gearhintv12live::Candidate::None;
    out.remainingMs = 0;
    if (!out.speedCut) out.reason = gearhintv12live::Reason::Stale;
  } else if (out.remainingMs > age) out.remainingMs -= age;
  return out;
}
static inline bool gearShiftProfileAvailable(const gearshift::Config &cfg) {
  if (vehicleProfileSetupMode || vehicleProfileNvsError || canSubsystemBusy ||
      canUsbTxHeld() || canUsbPassive() || canTxAdministrativeHold) return false;
  if (!gearShiftConfiguredSpeedSupported(cfg)) return false;
  if (!gearShiftProtocolSupported(activeVehicleProfile == VEHICLE_MODEL_Y_JUNIPER, cfg.protocol)) return false;
  for (uint8_t bus = 0; bus < P4_CAN_COUNT; ++bus) {
    if (!p4CanOnline[bus] || p4CanState[bus] != TWAI_STATE_RUNNING) return false;
  }
  return true;
}
static inline gearshift::Decision gearShiftDecisionSnapshot(
    const gearshift::Config &cfg, const gearhint::DisplayHintObserver &vision,
    gearhintv12live::Observer &live, uint8_t speedBus, uint32_t now,
    bool profileAvailable, gearshift::SafetyInputs &safety,
    gearhintv12live::Inputs &liveInputs,
    gearhintv12live::PrearmResult &prearm) {
  // No radar scan or candidate/steering evaluation above the hard limit.
  auto in=live.inputs(speedBus,now,false);
  liveInputs=in;
  safety=gearShiftSafetyFromInputs(in,now,activeVehicleProfile != VEHICLE_MODEL_Y_JUNIPER);
  const bool speedCut=gearhintv12live::hardSpeedCut(in,now,cfg.hardCutSpeedKph);
  live.setDecisionSpeedCut(speedCut || !safety.speedValid);
  if(speedCut || !profileAvailable || !safety.speedValid) {
    gearShiftPrearmTracker.reset(); prearm={}; prearm.speedCut=speedCut;
    prearm.reason=speedCut?gearhintv12live::Reason::HardSpeedCut:
        !profileAvailable?gearhintv12live::Reason::ReceiverUnavailable:gearhintv12live::Reason::SpeedInvalid;
    return {};
  }
  in=live.inputs(speedBus,now);
  liveInputs=in;
  gearhintv12live::Config liveCfg;
  liveCfg.requireSeatbelt=cfg.requireSeatbelt; liveCfg.brakeBypass=cfg.brakeBypass;
  liveCfg.requireSteering=cfg.requireSteering;
  liveCfg.steeringFallback=cfg.steeringFallback; liveCfg.parkSteeringFallback=cfg.parkSteeringFallback;
  liveCfg.maxSpeedKph=cfg.maxSpeedKph; liveCfg.hardCutSpeedKph=cfg.hardCutSpeedKph;
  liveCfg.cooldownMs=cfg.cooldownMs; liveCfg.pConfirmDeg=cfg.parkConfirmDeg;
  liveCfg.drConfirmDeg=cfg.driveReverseConfirmDeg; liveCfg.obstacleDeg=cfg.obstacleConfirmDeg;
  liveCfg.obstacleThresholdCm=cfg.obstacleThresholdCm;
  liveCfg.parkSideThresholdCm=cfg.parkSideThresholdCm;
  liveCfg.parkRearDeltaCm=cfg.parkRearDeltaCm;
  // The 2021 Model Y field observation maps negative relative motion to left.
  // Juniper has not been calibrated, so its P selector remains display-only.
  liveCfg.parkSteeringCalibrated=activeVehicleProfile==VEHICLE_MODEL_Y_LEGACY;
  liveCfg.parkSteeringLeftIsNegative=true;
  gearhint::HintResult pair;
  if(cfg.protocol!=gearshift::Protocol::V12)
    pair=vision.result(now,profileAvailable,gearhint::kPrearmPairHoldMs);
  gearhintv12live::Proposal visionProposal;
  if(pair.hint!=gearhint::DisplayHint::None) {
    visionProposal.candidate=pair.hint==gearhint::DisplayHint::Forward?
        gearhintv12live::Candidate::Forward:gearhintv12live::Candidate::Reverse;
    visionProposal.reason=gearhintv12live::Reason::CandidateReady;
    visionProposal.rule="V13V14_PAIR";
  }
  const bool hasPairCandidate = visionProposal.candidate != gearhintv12live::Candidate::None &&
      !gearhintv12live::sameGear(visionProposal.candidate,in.gear);
  const bool visionSelected = gearShiftVehiclePairOnly(activeVehicleProfile == VEHICLE_MODEL_Y_JUNIPER, cfg.protocol) ||
      (cfg.protocol == gearshift::Protocol::Auto && hasPairCandidate);
  if(cfg.protocol==gearshift::Protocol::Auto&&hasPairCandidate) {
    auto radar=in.front.valid&&in.rear.valid?gearhintv12live::propose(in,liveCfg):gearhintv12live::Proposal{};
    if(gearhintv12live::sameGear(radar.candidate,in.gear)) radar={};
    if(radar.candidate!=gearhintv12live::Candidate::None&&radar.candidate!=visionProposal.candidate) {
      gearShiftPrearmTracker.reset(); prearm={};
      prearm.reason=gearhintv12live::Reason::ProbeUnknown;return {};
    }
  }
  prearm=gearShiftPrearmTracker.update(in,now,liveCfg,visionSelected?&visionProposal:nullptr);
  if(prearm.source==gearhintv12live::CandidateSource::VehiclePair&&pair.remainingMs<prearm.remainingMs)
    prearm.remainingMs=pair.remainingMs;
  gearshift::Decision decision;
  if(prearm.ready&&!(prearm.radarSteeringRequired&&
      prearm.source==gearhintv12live::CandidateSource::Radar)) {
    decision.valid=true;
    decision.target=prearm.candidate==gearhintv12live::Candidate::Forward?gearshift::Target::Drive:gearshift::Target::Reverse;
    decision.source=gearhintv12live::sourceName(prearm.source);
  }
  return decision;
}

// Diagnostics only. Caller holds gearHintDisplayMux and gearShiftMux.
static inline void gearShiftDiagRecord(uint32_t now, bool profileAvailable,
    const gearshift::Config &cfg, const gearshift::SafetyInputs &safety,
    const gearshift::Decision &decision, const gearhintv12live::PrearmResult &prearm,
    const gearshift::TemplateObserver &templates, gearshift::Deny deny) {
  using namespace gearshiftdiag;
  Entry e;
  e.ms = now; e.brakeEpoch = safety.brakeEpoch;
  const int sp = safety.speedCentiKph;
  e.speedCentiKph = static_cast<int16_t>(sp > 32767 ? 32767 : sp < -32768 ? -32768 : sp);
  e.gear = static_cast<int8_t>(safety.gear); e.driverBrake = static_cast<int8_t>(safety.driverBrake);
  e.brakeApply = static_cast<int8_t>(safety.brakeApply);
  e.brakeLamp = static_cast<int8_t>(safety.brakeLamp);
  e.accelerator = static_cast<int8_t>(safety.accelerator > 127 ? 127 : safety.accelerator);
  e.deny = static_cast<uint8_t>(deny);
  gearshift::Decision probe; probe.authorizeDuringBrakeHold = true;
  gearshift::SafetyInputs held = safety; held.brakeEpochValid = true;
  e.safetyDeny = static_cast<uint8_t>(gearshift::safetyDeny(held, cfg, probe));
  e.prearmReason = static_cast<uint8_t>(prearm.reason);
  e.prearmSource = static_cast<uint8_t>(prearm.source);
  e.prearmCandidate = static_cast<uint8_t>(prearm.candidate);
  e.engineState = static_cast<uint8_t>(gearShiftEngine.state.state);
  e.decisionTarget = static_cast<uint8_t>(decision.valid ? decision.target : gearshift::Target::None);
  const auto pair = gearHintPrearmVisionObserver.result(now, profileAvailable, gearhint::kPrearmPairHoldMs);
  e.pairReason = static_cast<uint8_t>(pair.reason); e.pairHint = static_cast<uint8_t>(pair.hint);
  const auto &a = gearShiftDiag.advice; const auto &d = gearShiftDiag.direction;
  if (a.seen && a.dlc >= 4) { e.adviceRaw3 = a.data[3]; const uint32_t g = now - a.ms; e.adviceAgeMs = g > 65534 ? 65534 : g; }
  if (d.seen && d.dlc >= 2) { e.directionRaw1 = d.data[1]; const uint32_t g = now - d.ms; e.directionAgeMs = g > 65534 ? 65534 : g; }
  uint8_t f = 0;
  if (safety.brakeEdge) f |= FlagBrakeEdge;
  if (safety.brakeEpochValid) f |= FlagBrakeEpochValid;
  if (gearshift::templateReady(templates.v12, now)) f |= FlagTplV12Ready;
  if (gearshift::templateReady(templates.v13V14, now)) f |= FlagTplV13Ready;
  if (prearm.sameGearIgnored) f |= FlagSameGearIgnored;
  if (prearm.ready) f |= FlagPrearmReady;
  if (safety.speedValid) f |= FlagSpeedValid;
  if (profileAvailable) f |= FlagProfileAvailable;
  e.flags = f;
  gearShiftDiag.record(e);
}

static inline void gearShiftServiceTick() {
  // Never compete with a physical stalk action on the same VEH route.
  if (gearStalkYieldActive()) {
    GearShiftBarrierGuard barrier;
    if (barrier.held) {
      portENTER_CRITICAL(&gearShiftMux);
      gearShiftEngine.cancelPending(millis());
      gearShiftParkBrakeSync.reset();
      gearShiftPrearmTracker.reset();
      gearShiftScrollReset(); gearShiftPressParkReset();
      portEXIT_CRITICAL(&gearShiftMux);
    }
    return;
  }
  static uint32_t nextServiceMs = 0;
  const uint32_t now = static_cast<uint32_t>(millis());
  if (static_cast<int32_t>(now - nextServiceMs) < 0) return;
  GearShiftBarrierGuard barrier;if(!barrier.held)return;
  nextServiceMs = now + 10; // reduced to 100ms by hard speed cut below

  gearshift::Action action;
  gearshift::Config cfg;
  gearshift::EngineState engineState;
  gearshift::TemplateObserver templates;
  gearshift::SafetyInputs safety;
  gearshift::Decision decision;
  gearhintv12live::Inputs liveInputs;
  bool profileAvailable = false;
  bool txFailed = false;
  CanFrame frame = {};

  // Keep the receive observers stable while the one-shot action is built and
  // submitted. p4CanSendFrame() is non-blocking; this critical section is short.
  portENTER_CRITICAL(&gearHintDisplayMux);
  portENTER_CRITICAL(&gearShiftMux);
  cfg = gearShiftConfig;
  templates = gearShiftTemplateObserver;
  const auto brakeLightCopy = gearShiftBrakeLightObserver;
  profileAvailable = gearShiftProfileAvailable(cfg);
  gearhintv12live::PrearmResult prearm;
  decision = gearShiftDecisionSnapshot(cfg, gearHintPrearmVisionObserver,
      gearHintV12LiveObserver, gearShiftSpeedLogicalBus(activeProfileIsYl(), cfg.speedBus), now, profileAvailable, safety,
      liveInputs, prearm);
  gearShiftLastPrearmMs = now;
  if(prearm.speedCut) nextServiceMs = now + 100;
  const bool brakePressed = safety.driverBrake == 2;
  safety.brakeEdge = gearShiftBrakeEpochTracker.update(
      brakePressed, safety.driverBrake == 1 || safety.driverBrake == 2);
  safety.brakeEpoch = gearShiftBrakeEpochTracker.epoch();
  safety.brakeEpochValid = gearShiftBrakeEpochTracker.armed(brakePressed);
  safety.brakeLamp = brakeLightCopy.value(now);
  const bool bothValid = brakeLightCopy.bothValid(now);
  const bool conflict = bothValid && safety.brakeLamp<0;
  // Aging one report out cannot resolve a previously observed conflict.
  if (safety.brakeEdge) gearShiftParkBrakeSync.reset();
  if (gearShiftParkBrakeSync.requirePair && !bothValid) safety.brakeLamp = -1;
  liveInputs.brakeLamp = safety.brakeLamp;

  // As in Prerealease, a continuously valid pedal press can outlast
  // individual CAN samples. Only contradictory lamp reports start a timer.
  const bool conflictExpired = gearShiftParkBrakeSync.armed &&
      gearShiftParkBrakeSync.conflicting && !gearShiftParkBrakeSync.fired &&
      uint32_t(now-gearShiftParkBrakeSync.conflictStartMs)>=kParkLampConflictMs;
  const bool lostHold = gearShiftParkBrakeSync.armed &&
      gearShiftParkBrakeSync.initialLamp==1 && safety.brakeLamp!=1;
  if (!safety.brakeEdge && (conflictExpired || lostHold))
    gearShiftParkBrakeSync.reset();
  gearshift::Decision heldBrake;
  heldBrake.authorizeDuringBrakeHold = true;
  if (!profileAvailable || !safety.speedValid ||
      (safety.brakeLamp<0 && !conflict) ||
      (liveInputs.gear==1 && !gearshift::safetyReady(safety,cfg,heldBrake))) {
    gearShiftParkBrakeSync.reset();
    if (liveInputs.gear==1) safety.brakeEdge=false;
  }
  // Park requests wait for the real brake-light state. A pedal edge only
  // arms the synchronizer; it never sends a request before the hydraulic
  // lamp is observed (or after a bounded AutoHold dwell).
  if (liveInputs.gear == 1) {
    if (safety.brakeEdge) {
      gearShiftParkBrakeSync.activeEpoch = safety.brakeEpoch;
      gearShiftParkBrakeSync.pressStartMs = now;
      gearShiftParkBrakeSync.initialLamp = safety.brakeLamp;
      gearShiftParkBrakeSync.armed = true;
      gearShiftParkBrakeSync.fired = false;
      safety.brakeEdge = false;
    } else if (brakePressed && gearShiftParkBrakeSync.armed &&
               !gearShiftParkBrakeSync.fired &&
               safety.brakeEpoch == gearShiftParkBrakeSync.activeEpoch) {
      bool trigger = false;
      if (gearShiftParkBrakeSync.initialLamp <= 0) {
        if (safety.brakeLamp == 1) trigger = true;
      } else if (static_cast<uint32_t>(now - gearShiftParkBrakeSync.pressStartMs) >= 150) {
        trigger = true;
      }
      if (trigger) {
        gearShiftParkBrakeSync.fired = true;
        safety.brakeEdge = true;
      }
    }
  } else {
    gearShiftParkBrakeSync.reset();
  }
  if (!conflict) gearShiftParkBrakeSync.conflicting=false;
  if (gearShiftParkBrakeSync.armed && conflict && !gearShiftParkBrakeSync.conflicting) {
    gearShiftParkBrakeSync.conflicting=true;
    gearShiftParkBrakeSync.conflictStartMs=now;
    gearShiftParkBrakeSync.requirePair=true;
  }
  if (!brakePressed) gearShiftParkBrakeSync.reset();

  if (cfg.scrollEnabled && cfg.scrollBrakeAuth) {
    if (brakePressed) gearScrollAuthorized = true;
    const int speedNow = safety.speedCentiKph < 0 ? -safety.speedCentiKph : safety.speedCentiKph;
    if (safety.speedValid && speedNow > static_cast<int>(cfg.maxSpeedKph) * 100)
      gearScrollAuthorized = false;
  } else {
    gearScrollAuthorized = false;
  }
  // D/R radar steering confirmation is brake-first. A ready radar candidate
  // on the edge locks radar priority; relative wheel motion then executes.
  bool radarPriority=false;
  if(cfg.requireSteering&&liveInputs.gear!=1&&!prearm.speedCut&&profileAvailable) {
    gearhintv12live::Config liveCfg;
    liveCfg.requireSeatbelt=cfg.requireSeatbelt; liveCfg.brakeBypass=cfg.brakeBypass;
    liveCfg.requireSteering=cfg.requireSteering;
    liveCfg.steeringFallback=cfg.steeringFallback; liveCfg.parkSteeringFallback=cfg.parkSteeringFallback;
    liveCfg.maxSpeedKph=cfg.maxSpeedKph; liveCfg.hardCutSpeedKph=cfg.hardCutSpeedKph;
    liveCfg.cooldownMs=cfg.cooldownMs; liveCfg.pConfirmDeg=cfg.parkConfirmDeg;
    liveCfg.drConfirmDeg=cfg.driveReverseConfirmDeg; liveCfg.obstacleDeg=cfg.obstacleConfirmDeg;
    liveCfg.obstacleThresholdCm=cfg.obstacleThresholdCm;
    liveCfg.parkSideThresholdCm=cfg.parkSideThresholdCm;
    liveCfg.parkRearDeltaCm=cfg.parkRearDeltaCm;
    auto radar=gearShiftRadarSteeringTracker.update(liveInputs,now,liveCfg,
        safety.brakeEpoch,safety.brakeEdge,safety.brakeEpochValid,
        prearm.ready&&prearm.source==gearhintv12live::CandidateSource::Radar,
        prearm.candidate);
    if(radar.radarPriority) {
      prearm=radar; radarPriority=true;
      if(radar.ready) {
        decision.valid=true;
        decision.target=radar.candidate==gearhintv12live::Candidate::Forward?
            gearshift::Target::Drive:gearshift::Target::Reverse;
        decision.source=gearhintv12live::sourceName(radar.source);
        decision.authorizeDuringBrakeHold=true;
      }
    }
  }
  // Radar/pair keeps its pre-brake candidate priority. Only when it has no
  // executable candidate does brake-held manual steering record a baseline and
  // potentially trigger during the same pedal press.
  if(!decision.valid && !prearm.speedCut && profileAvailable && !radarPriority) {
    const bool manualEnabled=liveInputs.gear==1?cfg.parkSteeringFallback:cfg.steeringFallback;
    if(manualEnabled) {
      gearhintv12live::Config liveCfg;
      liveCfg.requireSeatbelt=cfg.requireSeatbelt; liveCfg.brakeBypass=cfg.brakeBypass;
      liveCfg.requireSteering=cfg.requireSteering;
      liveCfg.steeringFallback=cfg.steeringFallback; liveCfg.parkSteeringFallback=cfg.parkSteeringFallback;
      liveCfg.parkSteeringCalibrated=activeVehicleProfile==VEHICLE_MODEL_Y_LEGACY;
      liveCfg.parkSteeringLeftIsNegative=true;
      liveCfg.maxSpeedKph=cfg.maxSpeedKph; liveCfg.hardCutSpeedKph=cfg.hardCutSpeedKph;
      liveCfg.cooldownMs=cfg.cooldownMs; liveCfg.pConfirmDeg=cfg.parkConfirmDeg;
      liveCfg.drConfirmDeg=cfg.driveReverseConfirmDeg; liveCfg.obstacleDeg=cfg.obstacleConfirmDeg;
      liveCfg.obstacleThresholdCm=cfg.obstacleThresholdCm;
      liveCfg.parkSideThresholdCm=cfg.parkSideThresholdCm;
      liveCfg.parkRearDeltaCm=cfg.parkRearDeltaCm;
      auto manual=gearShiftBrakeSteeringTracker.update(liveInputs,now,liveCfg,
          safety.brakeEpoch,safety.brakeEdge,safety.brakeEpochValid);
      prearm=manual;
      if(manual.ready) {
        decision.valid=true;
        decision.target=manual.candidate==gearhintv12live::Candidate::Forward?
            gearshift::Target::Drive:gearshift::Target::Reverse;
        decision.source=gearhintv12live::sourceName(manual.source);
        decision.authorizeDuringBrakeHold=true;
      }
    }
  }
  // Wheel actions are explicit driver commands and take priority over derived
  // radar/vehicle-pair/steering candidates. Press-to-P is evaluated last so
  // it wins if both MUX1 controls arrive in the same service interval.
  if(!prearm.speedCut && cfg.scrollEnabled)
    gearShiftScrollRequest(cfg, gearHintV12LiveObserver, safety, now, decision);
  if(!prearm.speedCut && cfg.pressParkMode != 0)
    gearShiftPressParkRequest(cfg, gearHintV12LiveObserver, safety, now, decision);
  const auto requiredProtocol = gearShiftEffectiveProtocol(
      activeVehicleProfile == VEHICLE_MODEL_Y_JUNIPER, gearshift::Protocol::Auto);
  action = gearShiftEngine.service(now, profileAvailable, safety, cfg,
                                   decision, templates, requiredProtocol);
  gearShiftLastPrearm = prearm;
  engineState = gearShiftEngine.state;
  gearShiftLastDeny = action.reason;
  if(prearm.speedCut) gearShiftLastDeny = gearshift::Deny::HardSpeedCut;
  gearShiftLastSafety = safety;
  gearShiftLastDecision = decision;
  gearShiftLastInputs = liveInputs;
  if (action.send) gearScrollAuthorized = false;
  if (gearShiftServiceCount != UINT32_MAX) ++gearShiftServiceCount;
  if (cfg.enabled || gearShiftDiagWhenDisabled)
    gearShiftDiagRecord(now, profileAvailable, cfg, safety, decision, prearm, templates, gearShiftLastDeny);
  portEXIT_CRITICAL(&gearShiftMux);

  if (action.send) {
    // SmartShift templates live on feature route A: BODY on standard profiles,
    // PARTY/VEHICLE on the YL topology.
    frame.bus = p4CanBusA();
    frame.can_id = action.canId;
    frame.can_dlc = action.dlc;
    memcpy(frame.data, action.data, sizeof(frame.data));
    const esp_err_t result = p4CanSendFrame(&frame);
    gearShiftLastTxResult = static_cast<int32_t>(result);
    gearShiftLastTxMs = now;
    txFailed = result != ESP_OK;
    if (txFailed) {
      portENTER_CRITICAL(&gearShiftMux);
      gearShiftEngine.state.state = gearshift::ExecutionState::Failed;
      gearShiftEngine.state.resultMs = now;
      gearShiftEngine.state.lastAttemptMs = now;
      if (gearShiftEngine.state.failures != UINT32_MAX) ++gearShiftEngine.state.failures;
      engineState = gearShiftEngine.state;
      gearShiftLastDeny = gearshift::Deny::TxFailed;
      gearShiftDiagRecord(now, profileAvailable, cfg, safety, decision, gearShiftLastPrearm, templates, gearShiftLastDeny);
      portEXIT_CRITICAL(&gearShiftMux);
    }
  }
  portEXIT_CRITICAL(&gearHintDisplayMux);
}

// Caller owns the TX barrier during a recovery epoch transition.
static void gearShiftInvalidateInputs(){
 for(uint8_t bus=0;bus<3;bus++)gearHintDisplayInvalidateBus(bus);
  portENTER_CRITICAL(&gearShiftMux);gearShiftPrearmTracker.reset();gearShiftBrakeSteeringTracker.reset();gearShiftRadarSteeringTracker.reset();gearShiftScrollReset();gearShiftPressParkReset();gearShiftParkBrakeSync.reset();gearShiftLastPrearm={};gearShiftLastInputs={};gearShiftBrakeEpochTracker.update(false,false);gearShiftEngine.cancelPending(millis());portEXIT_CRITICAL(&gearShiftMux);
 // Preserve the brake epoch / consumed-action state: recovery cannot create a new press.
}
static void gearShiftTask(void*){
  for(;;){
#ifdef ARDUINO
    const uint64_t started=esp_timer_get_time();
#endif
    gearShiftServiceTick();
#ifdef ARDUINO
    shiftMonitor.finish(started);
#endif
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
