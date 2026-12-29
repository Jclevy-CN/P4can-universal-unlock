#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include "config_transaction.h"
#include "lighting/body_switch_arbiter.h"

// ─────────────────────────────────────────────────────────────
// 任意门开门自动双闪
//
// 实车链路（和 0x3B3 无关，那条本车无效）：
//   门状态   0x102 / 0x103  d[0] 四个半字节，1 = 开，2 = 关
//            0x102：低 4 位左前，高 4 位左后；0x103：低 4 位右前，高 4 位右后
//   执行帧   0x3C2  MUX0（d[0] & 0x03 == 0），模拟顶灯双闪实体键：
//            d[0] bit3 上升沿 = 按下，下降沿 = 松开；bit2 是喇叭，发前必须清
//   闭环     0x3F5  d[0] bit4 = 双闪激活（亮/灭间隙都为 1，关闭后清 0）
//
// 为什么这次敢碰 0x3C2（它刚把换挡搞坏过）：
//   1) 单帧脉冲，不是周期重发 —— 一次开门最多两帧（按 + 松）；
//   2) 只在「刚收到原车 0x3C2 MUX0 后 45 ms 内」发，跟着原车周期走，
//      不额外占用总线时隙，也不让车机看到两帧时序打架；
//   3) 整帧照抄原车最新模板，只翻 d[0] 的 bit2/bit3 两个位，其余字节
//      逐字节相同 —— 陈旧模板覆盖新状态的风险被消掉；
//   4) 650 ms 冷却 + 0x3F5 bit4 闭环确认，不重复不确定的翻转；
//   5) 车主自己按双闪、或双闪本来就开着，立刻放弃所有权，绝不反抢。
//
// 点亮时长（2026-12-13 加，车主提议）
//   原来只有一条规则：全门关闭 400 ms 后立刻按一次关掉。路边放人下车时
//   关门太快，双闪一闪就灭，来不及提醒后车。现在多一个「最短点亮时长」：
//   · 0（默认）= 关门即灭，和旧行为完全一致；
//   · 5 / 10 / 30 秒 = 从自动点亮那一刻算，至少闪这么久，关门早了也继续；
//   · 一直闪 = 关门不熄，正常情况下由车主手动关或 10 分钟超时结束；禁用、失联后由驾驶员接管。
//   计时基准是 autoOnMs（我们按下双闪的那一刻），不是门沿 —— 门反复开合
//   不会把时间越攒越长。
// ─────────────────────────────────────────────────────────────

namespace doorhazard {

static constexpr uint16_t ID_DOOR_L   = 0x102u;
static constexpr uint16_t ID_DOOR_R   = 0x103u;
static constexpr uint16_t ID_SWITCH_L = 0x3C2u;
static constexpr uint16_t ID_LIGHTING = 0x3F5u;

static constexpr uint8_t DOOR_FL = 0x1u;
static constexpr uint8_t DOOR_FR = 0x2u;
static constexpr uint8_t DOOR_RL = 0x4u;
static constexpr uint8_t DOOR_RR = 0x8u;

static constexpr uint8_t D0_BIT_HORN  = 0x04u;   // 喇叭，发帧前清零
static constexpr uint8_t D0_BIT_HAZARD = 0x08u;  // 双闪键按下

static constexpr uint32_t TPL_MAX_AGE_MS   = 10000u;
static constexpr uint32_t WINDOW_MS        = 45u;    // 收到原车 MUX0 后的发送窗
static constexpr uint32_t RELEASE_MS       = 50u;    // 按下 → 松开
static constexpr uint32_t COOLDOWN_MS      = 650u;   // 一次翻转后的观察期
static constexpr uint32_t LIGHT_MAX_AGE_MS = 600u;   // 0x3F5 状态有效期
static constexpr uint32_t DOOR_MAX_AGE_MS = 1000u;   // 每扇所选车门必须独立确认
static constexpr uint32_t WANT_TIMEOUT_MS  = 6000u;  // 等不到窗口就放弃（仅用于开灯）
static constexpr uint32_t USER_SUPPRESS_MS = 4000u;  // 车主手动操作后静默
static constexpr uint32_t DOOR_SETTLE_MS   = 400u;   // 全门关闭确认
static constexpr uint32_t ECHO_WINDOW_MS   = 30u;
// Match upstream: the car can continue reporting our press beyond the exact
// echo window. A real manual press during this guard cannot be distinguished.
static constexpr uint32_t SELF_PRESS_GUARD_MS = 400u;
static constexpr uint32_t CLOSE_RETRY_MAX_MS = 120000u;  // 关灯最多重试 2 分钟
static constexpr uint32_t AUTO_ON_MAX_MS     = 300000u;  // 自动点亮兜底：5 分钟必熄
// 「一直闪」模式不因关门熄灭，但也不能真的永远亮着（忘记关就耗电 + 扰民），
// 给一个 10 分钟硬顶。
static constexpr uint32_t FOREVER_MAX_MS     = 600000u;

static constexpr uint8_t  CFG_VERSION = 2u;
static constexpr uint16_t HOLD_FOREVER = 0xFFFFu;   // holdSec 取这个值 = 一直闪
static constexpr uint16_t HOLD_MAX_SEC = 600u;      // 定时模式上限 10 分钟

struct Config {
  bool enabled = false;
  uint8_t doors = 0x0Fu;   // 默认四门
  // 最短点亮时长：0 = 关门即灭；2/5/10/30 = 至少闪 N 秒；HOLD_FOREVER = 一直闪
  // （N 秒是通用参数，接口接受 1..600，页面上给 2/5/10/30 四档）
  uint16_t holdSec = 0u;
};

struct Runtime {
  // 模板
  bool tplValid = false;
  uint32_t tplMs = 0;
  uint8_t tpl[8] = {};
  uint8_t tplDlc = 8;
  // 门
  bool doorOpen[4] = {false, false, false, false};  // FL / FR / RL / RR
  uint8_t openBits = 0;
  uint32_t doorMs = 0;
  uint32_t doorSeenMs[4] = {};
  bool doorValid[4] = {};
  bool baselineClosed = false;
  uint32_t allClosedMs = 0;
  bool prevAnyOpen = false;
  // 灯光态
  bool lightOn = false;
  bool lightSeen = false;
  uint32_t lightMs = 0;
  // 状态机
  bool wantToggle = false;
  bool expectOn = false;
  uint32_t wantSinceMs = 0;
  uint8_t tries = 0;
  bool pulsePressed = false;   // 已发按下，等释放
  uint32_t releaseAtMs = 0;
  uint32_t lastPulseMs = 0;
  bool waitingFeedback = false;
  uint32_t commandMs = 0;
  bool autoOwned = false;
  bool handoffRequired = false; // Sticky until fresh OFF or explicit manual action.
  uint8_t handoffReason = 0; // 1=observation loss, 2=feedback uncertainty, 3=config change, 4=close window timeout
  bool closeLatch = false;     // 关门后待熄灭：只等待首次有效发送窗口
  uint32_t autoOnMs = 0;       // 自动点亮时刻，用于 5 分钟兜底熄灭
  uint32_t closeLatchMs = 0;   // 关灯意图起始时刻
  bool userSuppressed = false;
  uint32_t manualPressMs = 0;
  // 自发回环
  bool selfSent = false;
  uint32_t selfSentMs = 0;
  uint8_t selfData[8] = {};
  uint8_t selfDlc = 8;
  bool selfPressSeen = false;
  uint32_t selfPressMs = 0;
  // 诊断
  uint32_t txOk = 0;
  uint32_t txFail = 0;
  uint32_t retries = 0;
  uint32_t skips = 0;       // 窗口/模板不满足
  uint32_t userBlocks = 0;  // 车主操作导致放弃
  uint32_t rx3C2 = 0;
  uint32_t rx3F5 = 0;
  uint32_t triggers = 0;
};

}  // namespace doorhazard

static doorhazard::Config doorHzCfg;
static doorhazard::Runtime doorHzRt;
static bool doorHzRxMissed = false;

// Keep raw frames in receive order, including manual presses. Never wait for
// flash or a sender from RX. Only copy bytes under the short queue spinlock.
struct DoorObservation {
  uint32_t ms, epoch;
  uint16_t id;
  uint8_t dlc, data[8];
};
static constexpr unsigned DOOR_RX_CAPACITY = 16;
static DoorObservation doorRx[DOOR_RX_CAPACITY];
static unsigned doorRxCount = 0;
static portMUX_TYPE doorRxMux = portMUX_INITIALIZER_UNLOCKED;

static void doorClearQueueLocked() {
  portENTER_CRITICAL(&doorRxMux);
  doorRxCount = 0;
  portEXIT_CRITICAL(&doorRxMux);
}

// Shared with recovery, Web configuration and the final CAN enqueue. Never
// wait on the barrier from a receive task, and never send outside it.
struct DoorHazardGuard {
  bool held;
  explicit DoorHazardGuard(unsigned wait = 0) : held(canTxBarrierMutex &&
      xSemaphoreTake(canTxBarrierMutex, wait) == pdTRUE) {}
  ~DoorHazardGuard() { if (held) xSemaphoreGive(canTxBarrierMutex); }
  DoorHazardGuard(const DoorHazardGuard &) = delete;
  DoorHazardGuard &operator=(const DoorHazardGuard &) = delete;
};

static bool doorHazardSupported() {
  return !vehicleProfileSetupMode && !vehicleProfileNvsError &&
         activeProfileBodyControlsSupported();
}

// Caller owns the TX barrier (or runs before CAN tasks start). Never carry
// ownership, stored observations or a pending toggle across an invalidation.
static void doorHazardInvalidateLocked(uint8_t reason = 1u) {
  bodySwitchDoorCancel(bodySwitchArbiter);
  doorClearQueueLocked();
  auto &rt = doorHzRt;
  const auto old = rt;
  rt = {};
  rt.handoffRequired = old.handoffRequired || old.autoOwned ||
      old.waitingFeedback || old.pulsePressed;
  rt.handoffReason = old.handoffRequired ? old.handoffReason :
      rt.handoffRequired ? reason : 0u;
  rt.txOk = old.txOk; rt.txFail = old.txFail;
  rt.retries = old.retries; rt.skips = old.skips;
  rt.userBlocks = old.userBlocks; rt.rx3C2 = old.rx3C2;
  rt.rx3F5 = old.rx3F5; rt.triggers = old.triggers;
}

// Incomplete observation sets must be allowed to accumulate across ticks.
static void doorHazardCancelIntentLocked() {
  bodySwitchDoorCancel(bodySwitchArbiter);
  auto &rt = doorHzRt;
  if (rt.autoOwned || rt.waitingFeedback || rt.pulsePressed) {
    rt.handoffRequired = true;
    if (!rt.handoffReason) rt.handoffReason = 1u;
  }
  rt.baselineClosed = rt.prevAnyOpen = false;
  rt.allClosedMs = 0;
  rt.wantToggle = rt.pulsePressed = rt.waitingFeedback = false;
  rt.autoOwned = rt.closeLatch = false;
  rt.autoOnMs = 0;
  rt.tries = 0;
}

static bool doorHazardConfigValid(const doorhazard::Config &c) {
  return c.doors <= 0x0Fu && (!c.enabled || c.doors != 0u) &&
         (c.holdSec == doorhazard::HOLD_FOREVER || c.holdSec <= doorhazard::HOLD_MAX_SEC);
}

// Validate the complete record; a corrupt v2 record must not resurrect v1.
static bool doorHazardDecodeConfig(const uint8_t *raw, size_t size, doorhazard::Config &out) {
  if (!raw || (size != 2u && size != 4u) || raw[0] > 1u || raw[1] > 0x0Fu) return false;
  doorhazard::Config c;
  c.enabled = raw[0] != 0;
  c.doors = raw[1];
  c.holdSec = size == 4u ? (uint16_t)(raw[2] | (uint16_t(raw[3]) << 8)) : 0u;
  if (!doorHazardConfigValid(c)) return false;
  out = c;
  return true;
}

static bool doorHazardConfigSave(const doorhazard::Config &c);

static constexpr configtxn::Keys doorHazardConfigKeys{"dhCfgA","dhCfgB","dhCfgCommit"};
static bool doorHzConfigOk=true;
static void doorHazardConfigLoad() {
  doorHzCfg={};doorHzConfigOk=true;uint8_t raw[4]={};size_t n=0;
  const auto status=configtxn::load("dhzLite",doorHazardConfigKeys,raw,sizeof(raw),n);
  doorhazard::Config c;
  if(status==configtxn::Result::Valid){
    doorHzConfigOk=doorHazardDecodeConfig(raw,n,c);
    if(doorHzConfigOk){c.enabled=c.enabled&&doorHazardSupported();doorHzCfg=c;}
    return;
  }
  if(status==configtxn::Result::Fault){doorHzConfigOk=false;return;}
  ConfigReadPreferences p;
  if(!p.begin("dhzLite",true)){doorHzConfigOk=false;return;}
  const bool v2=p.isKey("cfg_v2"),v1=!v2&&p.isKey("cfg_v1");
  if(!configReadHealthy(p)){doorHzConfigOk=false;return;}
  if(!v2&&!v1)return;
  const char *key=v2?"cfg_v2":"cfg_v1";n=v2?4u:2u;
  doorHzConfigOk=p.getBytesLength(key)==n&&p.getBytes(key,raw,n)==n&&configReadHealthy(p)&&doorHazardDecodeConfig(raw,n,c);
  p.end();
  if(doorHzConfigOk){
    if(!doorHazardSupported()||!v2)c.enabled=false;
    doorHzCfg=c;
  }
}

static bool doorHazardConfigSave(const doorhazard::Config &c) {
  if (!doorHazardConfigValid(c) || !doorHazardSupported()) return false;
  DoorHazardGuard guard(pdMS_TO_TICKS(100));
  if (!guard.held) return false;
  uint8_t raw[4] = {(uint8_t)(c.enabled ? 1u : 0u), (uint8_t)(c.doors & 0x0Fu),
                    (uint8_t)(c.holdSec & 0xFFu), (uint8_t)((c.holdSec >> 8) & 0xFFu)};
  const bool saved=configtxn::save("dhzLite",doorHazardConfigKeys,raw,sizeof(raw));
  doorHzConfigOk=saved;
  if (!saved) {
    doorHazardInvalidateLocked(3u);
    doorHzCfg.enabled = false;
    return false;
  }
  doorHazardInvalidateLocked(3u);
  doorHzCfg = c;
  return true;
}

// 单个半字节：1 = 开，2 = 关，其它（SNA / 未知）保持原状态不覆盖。
static inline bool doorHazardNibble(uint8_t nib, bool &out) {
  if (nib == 1u) { out = true; return true; }
  if (nib == 2u) { out = false; return true; }
  return false;
}

static inline uint8_t doorHazardBits(const bool *open) {
  uint8_t bits = 0u;
  if (open[0]) bits |= doorhazard::DOOR_FL;
  if (open[1]) bits |= doorhazard::DOOR_FR;
  if (open[2]) bits |= doorhazard::DOOR_RL;
  if (open[3]) bits |= doorhazard::DOOR_RR;
  return bits;
}

static inline bool doorHazardBusOk() {
  return doorHazardSupported() && !canTxAdministrativeHold && !canUsbPassive() &&
         !p4CanParkTxBlocked() && p4CanAllRunning();
}

static bool doorHazardDoorsFresh(const doorhazard::Runtime &rt, const doorhazard::Config &cfg, uint32_t now) {
  if (!cfg.doors) return false;
  for (uint8_t i = 0; i < 4; ++i) {
    if ((cfg.doors & (1u << i)) && (!rt.doorValid[i] ||
        uint32_t(now - rt.doorSeenMs[i]) > doorhazard::DOOR_MAX_AGE_MS)) return false;
  }
  return true;
}

// ── 点亮时长 ─────────────────────────────────────────────────
static inline bool doorHazardForever() {
  return doorHzCfg.holdSec == doorhazard::HOLD_FOREVER;
}
// 最短点亮毫秒数。「一直闪」用 10 分钟硬顶，等价于「等到兜底才灭」。
static inline uint32_t doorHazardHoldMs() {
  return doorHazardForever() ? doorhazard::FOREVER_MAX_MS
                             : (uint32_t)doorHzCfg.holdSec * 1000u;
}
// 从自动点亮那一刻（autoOnMs）起，闪够最短时长了没？
// 没认领过灯（车主自己开的不算我们的）→ 视为已满足，保持旧行为。
static inline bool doorHazardHoldSatisfied(uint32_t now) {
  auto &rt = doorHzRt;
  if (!rt.autoOwned) return true;
  return (uint32_t)(now - rt.autoOnMs) >= doorHazardHoldMs();
}

// 发一帧 0x3C2 MUX0：press=true 置 bit3，press=false 清 bit3；bit2 一律清零。
static bool doorHazardSendPulse(uint32_t now, bool press, bool *deferred = nullptr) {
  auto &rt = doorHzRt;
  if (deferred) *deferred = false;
  if (!doorHazardBusOk() || !rt.tplValid || rt.tplDlc != 8u ||
      (uint32_t)(now - rt.tplMs) > doorhazard::WINDOW_MS) {
    if (deferred) *deferred = true;
    rt.skips++;
    return false;
  }
  CanFrame out = {};
  out.bus = P4_BODY;
  out.can_id = doorhazard::ID_SWITCH_L;
  out.can_dlc = rt.tplDlc;
  memcpy(out.data, rt.tpl, sizeof(out.data));
  out.data[0] &= (uint8_t)~doorhazard::D0_BIT_HORN;
  if (press) out.data[0] |= doorhazard::D0_BIT_HAZARD;
  else       out.data[0] &= (uint8_t)~doorhazard::D0_BIT_HAZARD;

  if(!bodySwitchAdmit(bodySwitchArbiter,canTxBarrierState.epoch,now,0u,press,out.data[0]&3u)){
    if (deferred) *deferred = true;
    rt.skips++;return false;
  }
  const esp_err_t res = p4CanSendFrame(&out);
  bodySwitchDoorResult(bodySwitchArbiter,press,res==ESP_OK);
  if (res != ESP_OK) {
    rt.txFail++;
    return false;
  }
  rt.txOk++;
  rt.selfSent = true;
  rt.selfSentMs = now;
  rt.selfDlc = out.can_dlc;
  memcpy(rt.selfData, out.data, out.can_dlc);
  if (press) { rt.selfPressSeen = true; rt.selfPressMs = now; }
  return true;
}

static void doorApplyObservationLocked(const DoorObservation &obs) {
  const uint16_t id = obs.id;
  const uint8_t *d = obs.data;
  const uint8_t dlc = obs.dlc;
  const uint32_t nowMs = obs.ms;
  const uint32_t now = nowMs;
  auto &rt = doorHzRt;

  if (id == doorhazard::ID_DOOR_L || id == doorhazard::ID_DOOR_R) {
    if (dlc < 1u) {
      const uint8_t idx = id == doorhazard::ID_DOOR_L ? 0u : 1u;
      rt.doorValid[idx] = rt.doorValid[idx + 2u] = false;
      return;
    }
    const uint8_t lo = (uint8_t)(d[0] & 0x0Fu);
    const uint8_t hi = (uint8_t)((d[0] >> 4) & 0x0Fu);
    // 0x102 管左前/左后（索引 0/2），0x103 管右前/右后（索引 1/3）
    const uint8_t frontIdx = (id == doorhazard::ID_DOOR_L) ? 0u : 1u;
    const bool a = doorHazardNibble(lo, rt.doorOpen[frontIdx]);
    const bool b = doorHazardNibble(hi, rt.doorOpen[frontIdx + 2u]);
    rt.doorValid[frontIdx] = a; rt.doorValid[frontIdx + 2u] = b;
    rt.doorSeenMs[frontIdx] = a ? now : 0u;
    rt.doorSeenMs[frontIdx + 2u] = b ? now : 0u;
    if (!a && !b) return;   // 整帧都是 SNA/未知：什么都不动
    rt.openBits = doorHazardBits(rt.doorOpen);
    rt.doorMs = now;
    if ((rt.openBits & doorHzCfg.doors) == 0u) {
      if (rt.allClosedMs == 0u) rt.allClosedMs = now;
    } else {
      rt.allClosedMs = 0u;
    }
    return;
  }

  if (id == doorhazard::ID_LIGHTING) {
    rt.rx3F5++;
    if (dlc >= 1u) {
      rt.lightOn = (d[0] & 0x10u) != 0u;
      rt.lightSeen = true;
      rt.lightMs = now;
      if (!rt.lightOn && rt.handoffRequired) {
        rt.handoffRequired = false; rt.handoffReason = 0;
        rt.baselineClosed = false;
      }
    } else { rt.lightSeen = false; }
    return;
  }

  if (id == doorhazard::ID_SWITCH_L) {
    if (dlc != 8u) { rt.tplValid = false; return; }
    if ((d[0] & 0x03u) != 0u) return;   // 只认 MUX0
    rt.rx3C2++;
    // 自发回环：刚发的那帧原样回来，不算原车帧，也不算「车主在按」。
    const bool echo = rt.selfSent &&
                      (uint32_t)(now - rt.selfSentMs) <= doorhazard::ECHO_WINDOW_MS &&
                      dlc == rt.selfDlc && memcmp(d, rt.selfData, dlc) == 0;
    if (echo) {
      rt.selfSent = false;   // 一次发送只抵一次回显
      return;
    }
    // 干净模板：无喇叭、无双闪按下。否则宁可不用这一帧。
    if ((d[0] & doorhazard::D0_BIT_HORN) == 0u &&
        (d[0] & doorhazard::D0_BIT_HAZARD) == 0u) {
      rt.tplValid = true;
      rt.tplMs = now;
      rt.tplDlc = dlc;
      memcpy(rt.tpl, d, sizeof(rt.tpl));
    }
    // 车主自己在按双闪（bit3 为 1 且不是我们发的）→ 让位，别反抢开关。
    if ((d[0] & doorhazard::D0_BIT_HAZARD) != 0u) {
      // Upstream treats a short post-press interval as our reflected state.
      // This also masks a genuine manual press during the same interval.
      if (rt.selfPressSeen && uint32_t(now - rt.selfPressMs) < doorhazard::SELF_PRESS_GUARD_MS) return;
      bodySwitchDoorCancel(bodySwitchArbiter);
      rt.tplValid = false;
      rt.userSuppressed = true;
      rt.manualPressMs = now;
      rt.handoffRequired = false; rt.handoffReason = 0;
      rt.autoOwned = false;
      rt.closeLatch = false;   // 车主接管，撤销我们的待熄灭意图
      rt.autoOnMs = 0;
      rt.wantToggle = false;
      rt.waitingFeedback = false;
      rt.pulsePressed = false;
      rt.baselineClosed = false;
      rt.userBlocks++;
    }
    return;
  }
}

// Caller holds the TX barrier. Do not replay across recovery or overflow.
static bool doorDrainLocked() {
  DoorObservation batch[DOOR_RX_CAPACITY];
  portENTER_CRITICAL(&doorRxMux);
  const unsigned count = doorRxCount;
  if (count) memcpy(batch, doorRx, count * sizeof(batch[0]));
  doorRxCount = 0;
  portEXIT_CRITICAL(&doorRxMux);
  if (__atomic_exchange_n(&doorHzRxMissed, false, __ATOMIC_ACQ_REL)) {
    doorHazardInvalidateLocked();
    return false;
  }
  for (unsigned i = 0; i < count; ++i) {
    if (!batch[i].epoch || batch[i].epoch != canTxBarrierState.epoch) {
      doorHazardInvalidateLocked();
      return false;
    }
    doorApplyObservationLocked(batch[i]);
  }
  return true;
}

// 接收分发。bus 只认 P4_BODY。
static void doorHazardObserve(uint8_t bus, uint16_t id, const uint8_t *d, uint8_t dlc,
                              uint32_t nowMs, uint32_t epoch) {
  if (bus != P4_BODY || !doorHazardSupported() || d == nullptr || dlc > 8u ||
      (id != doorhazard::ID_DOOR_L && id != doorhazard::ID_DOOR_R &&
       id != doorhazard::ID_LIGHTING && id != doorhazard::ID_SWITCH_L)) return;
  portENTER_CRITICAL(&doorRxMux);
  if (doorRxCount == DOOR_RX_CAPACITY || !epoch) {
    __atomic_store_n(&doorHzRxMissed, true, __ATOMIC_RELEASE);
  } else {
    auto &obs = doorRx[doorRxCount++];
    obs.id = id; obs.dlc = dlc; obs.ms = nowMs; obs.epoch = epoch;
    memcpy(obs.data, d, dlc);
  }
  portEXIT_CRITICAL(&doorRxMux);
  DoorHazardGuard guard;
  if (guard.held) doorDrainLocked();
}

// 25 ms 一次的状态机 + 脉冲执行。now 用 millis()。
static void doorHazardTick(uint32_t now) {
  DoorHazardGuard guard;
  if (!guard.held) return;
  auto &rt = doorHzRt;
  if (!doorDrainLocked()) return;
  now = millis(); // queued frames can be newer than the caller timestamp
  if (!doorHazardBusOk()) {
    doorHazardInvalidateLocked();
    return;
  }
  if (rt.userSuppressed && uint32_t(now - rt.manualPressMs) >= doorhazard::USER_SUPPRESS_MS)
    rt.userSuppressed = false;
  if (!doorHzCfg.enabled || rt.handoffRequired) return;

  const bool lightFresh = rt.lightSeen && uint32_t(now - rt.lightMs) <= doorhazard::LIGHT_MAX_AGE_MS;
  const bool doorsFresh = doorHazardDoorsFresh(rt, doorHzCfg, now);
  const bool anyOpen = (rt.openBits & doorHzCfg.doors) != 0u;
  if (!lightFresh || !doorsFresh) {
    // Missing observations are not evidence that a door is shut or that a
    // toggle is required. Abort ownership and require a fresh closed baseline.
    doorHazardCancelIntentLocked();
    return;
  }

  // 1) 释放帧到点就发
  if (rt.pulsePressed && (int32_t)(now - rt.releaseAtMs) >= 0) {
    if (uint32_t(now - rt.commandMs) > doorhazard::LIGHT_MAX_AGE_MS) {
      doorHazardInvalidateLocked();
      return;
    }
    if (doorHazardSendPulse(now, false)) {
      rt.pulsePressed = false;
      rt.lastPulseMs = now;
    }
    return;
  }
  if (rt.pulsePressed) return;

  // Enqueue success is not vehicle confirmation. Do not repeat a toggle when
  // its effect is uncertain, even if the old reported value is still visible.
  if (rt.waitingFeedback) {
    const bool newer = (int32_t)(rt.lightMs - rt.commandMs) > 0;
    if (newer && rt.lightOn == rt.expectOn) {
      rt.waitingFeedback = false;
      rt.wantToggle = false;
      rt.closeLatch = false;
      rt.autoOwned = rt.expectOn;
      rt.autoOnMs = rt.autoOwned ? now : 0u;
      rt.tries = 0u;
    } else if (uint32_t(now - rt.commandMs) >= doorhazard::COOLDOWN_MS + doorhazard::RELEASE_MS) {
      doorHazardInvalidateLocked(2u);
    }
    return;
  }

  // 2) 门状态触发（只在全部关闭 → 任一门开 的上升沿，或反向）
  // A fresh all-closed observation is required after boot, recovery or a
  // configuration change. A door already open is never treated as an edge.
  if (!rt.baselineClosed) {
    if (!anyOpen) { rt.baselineClosed = true; rt.prevAnyOpen = false; rt.allClosedMs = now; }
    return;
  }
  if (rt.autoOwned && !rt.lightOn) {
    rt.autoOwned = false;
    rt.autoOnMs = 0;
    rt.closeLatch = false;
    rt.wantToggle = false;
  }
  // 全门关闭的计时必须**电平维护**且早于下面的熄灭判定：
  // 关门那一帧 allClosedMs 才被置成 now，若等「稳定 400 ms」成立再进入
  // 门沿分支，就永远等不到（详见下方熄灭判定的注释）。
  if (anyOpen) rt.allClosedMs = 0u;
  else if (rt.allClosedMs == 0u) rt.allClosedMs = now;

  if (doorHzCfg.enabled && anyOpen && !rt.prevAnyOpen) {
    rt.triggers++;
    rt.wantToggle = false;   // 新的开门事件覆盖掉尚未执行的关闭意图
    rt.closeLatch = false;
    if (!lightFresh) {
      // 不知道双闪现在什么状态就不按 —— 盲按可能把车主已经开着的双闪关掉。
      rt.skips++;
      rt.autoOwned = false;
    } else if (rt.lightOn) {
      // 开门前就开着：车主自己开的（autoOwned=false）不认领；本功能开的
      // （autoOwned=true）保留所有权，关门时仍然负责熄灭。
    } else if (!rt.autoOwned) {
      // Ownership is acquired only after fresh post-command confirmation.
      rt.autoOnMs = 0;
      rt.closeLatch = false;
      rt.wantToggle = true;
      rt.expectOn = true;
      rt.wantSinceMs = now;
      rt.tries = 0;
    } else {
      // 我们开过的双闪已经被车主关掉了：尊重车主，清所有权，不再反抢。
      rt.autoOwned = false;
      rt.closeLatch = false;
    }
  }
  // 关门自停：**电平触发**，明确不依赖门沿。
  // 旧写法把这个判定放在 `!anyOpen && prevAnyOpen` 分支里，还要求「已稳定
  // DOOR_SETTLE_MS」——而 allClosedMs 正是关门那一帧才置成 now，那一刻差值恒
  // ≈0，条件永不成立；下一 tick prevAnyOpen 已是 false，该分支再也不进。
  // 结果 closeLatch 永远不因关门置位，只能等 5 分钟兜底熄灯，
  // 现场表现就是「关门不灭，过几分钟自己关了」。
  if (!anyOpen && rt.autoOwned && !rt.closeLatch && rt.allClosedMs != 0u &&
      (uint32_t)(now - rt.allClosedMs) >= doorhazard::DOOR_SETTLE_MS &&
      doorHazardHoldSatisfied(now)) {
    rt.closeLatch = true;
    rt.closeLatchMs = now;
    rt.wantToggle = true;
    rt.expectOn = false;
    rt.wantSinceMs = now;
    rt.tries = 0u;
    P4CAN_SERIAL_PRINTF("[DHZ] doors closed %lu ms -> close latch\n",
                        (unsigned long)(now - rt.allClosedMs));
  }

  // 定时到点即关：选了 N 秒就该在 N 秒后灭，**不看门开没开**。
  // 旧写法把「定时」只当成关门判定的前置条件，再叠一层 5 分钟兜底，
  // 结果是「选了 5 秒，只要门还开着就一直闪，必须关门才灭」。
  if (!doorHazardForever() && doorHzCfg.holdSec > 0u && rt.autoOwned &&
      !rt.closeLatch &&
      (uint32_t)(now - rt.autoOnMs) >= doorHazardHoldMs()) {
    rt.closeLatch = true;
    rt.closeLatchMs = now;
    rt.wantToggle = true;
    rt.expectOn = false;
    rt.wantSinceMs = now;
    rt.tries = 0u;
    P4CAN_SERIAL_PRINTF("[DHZ] hold %u s elapsed -> close latch\n",
                        (unsigned)doorHzCfg.holdSec);
  }

  // 正常有效观测下的超时兜底；失联或所有权不明时不发关灯请求。
  // 定时模式已经在上面按设定值处理，这里只剩「关门即灭」和「一直闪」两种。
  const uint32_t autoMax = doorHazardForever()
      ? doorhazard::FOREVER_MAX_MS
      : doorhazard::AUTO_ON_MAX_MS;
  if ((doorHzCfg.holdSec == 0u || doorHazardForever()) && rt.autoOwned &&
      (uint32_t)(now - rt.autoOnMs) >= autoMax && !rt.closeLatch) {
    rt.closeLatch = true;
    rt.closeLatchMs = now;
    rt.wantToggle = true;
    rt.expectOn = false;
    rt.wantSinceMs = now;
    rt.tries = 0;
    P4CAN_SERIAL_PRINTLN("[DHZ] auto-on timeout -> force close latch");
  }
  rt.prevAnyOpen = anyOpen;

  // 3) 执行翻转脉冲：只在原车 0x3C2 MUX0 到达后的窗口内发
  if (!rt.wantToggle) return;
  if (rt.pulsePressed) return;
  if (rt.userSuppressed) {
    rt.wantToggle = false;
    rt.closeLatch = false;
    rt.skips++;
    return;
  }
  if ((uint32_t)(now - rt.lastPulseMs) < doorhazard::COOLDOWN_MS) return;

  // 闭环确认：若 0x3F5 报的状态已经是目标值（比如车主抢先手动翻了），
  // 这一趟就不按了。关灯方向额外清掉锁存，表示已确认熄灭。
  if (rt.lightOn == rt.expectOn) {
    rt.wantToggle = false;
    rt.tries = 0u;
    if (!rt.expectOn) {
      rt.closeLatch = false;
      rt.autoOwned = false;
      rt.autoOnMs = 0;
    }
    return;
  }
  // An open intent must still be relevant, and only confirmed owner state
  // may authorize a close intent. Do not toggle on stale or ambiguous input.
  if ((rt.expectOn && !anyOpen) || (!rt.expectOn && !rt.autoOwned)) {
    rt.wantToggle = false;
    rt.closeLatch = false;
    return;
  }
  // Bound the wait for an initial send window; never repeat a sent toggle.
  const uint32_t attemptLimit = rt.closeLatch
      ? doorhazard::CLOSE_RETRY_MAX_MS : doorhazard::WANT_TIMEOUT_MS;
  const uint32_t since = rt.closeLatch ? rt.closeLatchMs : rt.wantSinceMs;
  if ((uint32_t)(now - since) >= attemptLimit) {
    if (rt.closeLatch) {
      doorHazardCancelIntentLocked();
      rt.handoffReason = 4u;
      return;
    }
    rt.wantToggle = false;
    rt.tries = 0u;
    rt.closeLatch = false;
    rt.autoOwned = false;
    rt.autoOnMs = 0;
    return;
  }
  if (!rt.tplValid || (uint32_t)(now - rt.tplMs) > doorhazard::TPL_MAX_AGE_MS ||
      (uint32_t)(now - rt.tplMs) > doorhazard::WINDOW_MS) {
    rt.skips++;
    return;
  }
  if (__atomic_load_n(&doorHzRxMissed, __ATOMIC_ACQUIRE)) {
    doorHazardInvalidateLocked();
    return;
  }
  // A manual input may have arrived while this tick owned the barrier.
  portENTER_CRITICAL(&doorRxMux);
  const bool pendingRx = doorRxCount != 0;
  portEXIT_CRITICAL(&doorRxMux);
  if (pendingRx || __atomic_load_n(&doorHzRxMissed, __ATOMIC_ACQUIRE)) return;
  bool deferred = false;
  if (doorHazardSendPulse(now, true, &deferred)) {
    rt.pulsePressed = true;
    rt.waitingFeedback = true;
    rt.commandMs = now;
    rt.releaseAtMs = now + doorhazard::RELEASE_MS;
    rt.tries++;
    // 冷却从释放算起（释放分支会重写 lastPulseMs），这里只防重复触发
    rt.lastPulseMs = now;
  } else if (!deferred) {
    // A failed enqueue never becomes an unbounded retry request.
    doorHazardInvalidateLocked();
  }
}

// ── 页面 API ─────────────────────────────────────────────────
static String doorHazardStatsJson(bool &ok) {
  doorhazard::Runtime rt;
  doorhazard::Config cfg;
  bool supported;
  bool missed, configOk;
  {
    DoorHazardGuard guard(pdMS_TO_TICKS(100));
    if (!guard.held) { ok = false; return "{\"ok\":false,\"error\":\"busy\"}"; }
    rt = doorHzRt;
    cfg = doorHzCfg; configOk=doorHzConfigOk;
    supported = doorHazardSupported();
    missed = __atomic_load_n(&doorHzRxMissed, __ATOMIC_ACQUIRE);
  }
  ok = true;
  const uint32_t snapshotMs = (uint32_t)millis();
  const bool fresh = supported && !missed && doorHazardDoorsFresh(rt, cfg, snapshotMs);
  String j;
  j.reserve(420);
  j += "{\"ok\":true,\"enabled\":";
  j += (supported && cfg.enabled) ? "true" : "false";
  j += ",\"supported\":"; j += supported ? "true" : "false";
  j += ",\"configOk\":"; j += configOk ? "true" : "false";
  j += ",\"doorFresh\":"; j += fresh ? "true" : "false";
  j += ",\"doors\":"; j += String((unsigned)cfg.doors);
  j += ",\"holdSec\":"; j += String((unsigned)cfg.holdSec);
  j += ",\"holdForever\":"; j += (cfg.holdSec == doorhazard::HOLD_FOREVER) ? "true" : "false";
  {
    const uint32_t nowMs = (uint32_t)millis();
    uint32_t holdRemain = 0u;
    if (rt.autoOwned) {
      const uint32_t h = (cfg.holdSec == doorhazard::HOLD_FOREVER ? doorhazard::FOREVER_MAX_MS : uint32_t(cfg.holdSec) * 1000u);
      const uint32_t age = (uint32_t)(nowMs - rt.autoOnMs);
      holdRemain = age < h ? h - age : 0u;
    }
    j += ",\"holdRemainMs\":"; j += String((unsigned long)holdRemain);
  }
  j += ",\"openBits\":"; j += String((unsigned)rt.openBits);
  j += ",\"anyOpen\":";
  j += ((rt.openBits & cfg.doors) != 0u) ? "true" : "false";
  j += ",\"hazardOn\":";
  j += rt.lightOn ? "true" : "false";
  j += ",\"lightFresh\":";
  j += (supported && !missed && rt.lightSeen && (uint32_t)(millis() - rt.lightMs) <= doorhazard::LIGHT_MAX_AGE_MS)
           ? "true" : "false";
  j += ",\"handoffRequired\":"; j += (rt.handoffRequired || (missed && (rt.autoOwned || rt.waitingFeedback || rt.pulsePressed))) ? "true" : "false";
  j += ",\"handoffReason\":"; j += String((unsigned)rt.handoffReason);
  j += ",\"owned\":";
  j += rt.autoOwned ? "true" : "false";
  j += ",\"closeLatch\":"; j += rt.closeLatch ? "true" : "false";
  j += ",\"autoOnAgeMs\":";
  j += String((unsigned long)(rt.autoOwned ? (millis() - rt.autoOnMs) : 0u));
  j += ",\"tplSeen\":"; j += rt.tplValid ? "true" : "false";
  j += ",\"tplAgeMs\":"; j += String((unsigned long)(rt.tplValid ? (millis() - rt.tplMs) : 0u));
  j += ",\"want\":"; j += rt.wantToggle ? "true" : "false";
  j += ",\"expectOn\":"; j += rt.expectOn ? "true" : "false";
  j += ",\"tries\":"; j += String((unsigned)rt.tries);
  j += ",\"txOk\":"; j += String((unsigned long)rt.txOk);
  j += ",\"txFail\":"; j += String((unsigned long)rt.txFail);
  j += ",\"retries\":"; j += String((unsigned long)rt.retries);
  j += ",\"skips\":"; j += String((unsigned long)rt.skips);
  j += ",\"userBlocks\":"; j += String((unsigned long)rt.userBlocks);
  j += ",\"triggers\":"; j += String((unsigned long)rt.triggers);
  j += ",\"rx3C2\":"; j += String((unsigned long)rt.rx3C2);
  j += ",\"rx3F5\":"; j += String((unsigned long)rt.rx3F5);
  j += "}";
  return j;
}

static void httpDoorHazardStats() {
  bool ok;
  const String json = doorHazardStatsJson(ok);
  server.send(ok ? 200 : 503, "application/json", json);
}

static bool doorHazardParseDecimal(const String &value, uint32_t max, uint32_t &out) {
  if (!value.length() || value.length() > 5u) return false;
  uint32_t n = 0;
  for (unsigned i = 0; i < value.length(); ++i) {
    if (value[i] < '0' || value[i] > '9') return false;
    n = n * 10u + uint32_t(value[i] - '0');
    if (n > max) return false;
  }
  out = n;
  return true;
}

static void httpDoorHazardUpdate() {
  if (!doorHazardSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"unsupported-profile\"}");
    return;
  }
  if (!server.hasArg("enabled") && !server.hasArg("doors") && !server.hasArg("hold")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad-argument\"}");
    return;
  }
  doorhazard::Config next;
  {
    DoorHazardGuard guard(pdMS_TO_TICKS(100));
    if (!guard.held) { server.send(503, "application/json", "{\"ok\":false,\"error\":\"busy\"}"); return; }
    next = doorHzCfg;
  }
  if (server.hasArg("enabled")) {
    const String v = server.arg("enabled");
    if (v == "1" || v.equalsIgnoreCase("true")) next.enabled = true;
    else if (v == "0" || v.equalsIgnoreCase("false")) next.enabled = false;
    else { server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad-enabled\"}"); return; }
  }
  if (server.hasArg("doors")) {
    uint32_t m;
    if (!doorHazardParseDecimal(server.arg("doors"), 0x0Fu, m)) { server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad-doors\"}"); return; }
    next.doors = (uint8_t)m;
  }
  if (server.hasArg("hold")) {
    // 允许 0（关门即灭）/ 1..600（秒）/ forever（一直闪）
    const String raw = server.arg("hold");
    uint16_t hold = 0u;
    if (raw.equalsIgnoreCase("forever") || raw == "-1" || raw == "65535") {
      hold = doorhazard::HOLD_FOREVER;
    } else {
      uint32_t v;
      if (!doorHazardParseDecimal(raw, doorhazard::HOLD_MAX_SEC, v)) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad-hold\"}");
        return;
      }
      hold = (uint16_t)v;
    }
    next.holdSec = hold;
  }
  if (!doorHazardConfigValid(next)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid-config\"}");
    return;
  }
  if (!doorHazardConfigSave(next)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"save-failed\"}");
    return;
  }
  // On configuration changes, relinquish ownership. Never send a blind
  // toggle to switch off lights whose current owner is uncertain.
  httpDoorHazardStats();
}
