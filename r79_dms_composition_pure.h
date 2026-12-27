#pragma once

#include <stdint.h>

static constexpr uint8_t R79_DMS_ENABLE_CABIN_CAMERA_BIT_PURE = 43u;

enum R79DmsStockDispositionPure : uint8_t {
  R79_DMS_STOCK_NONE_PURE = 0,
  R79_DMS_STOCK_R79_OWNED_PURE = 1,
  R79_DMS_STOCK_DMS_ONLY_PURE = 2,
};

static inline bool driverMonitoringDisablePolicyActivePure(
    bool dmsEnabled, bool profileSupported, bool apStateValid, bool apActive) {
  return dmsEnabled && profileSupported && apStateValid && apActive;
}

static constexpr uint32_t DRIVER_MONITORING_DISABLE_DELAY_MS_PURE = 10000u;
struct DriverMonitoringDisableDelayPure {
  bool tracking = false;
  bool ready = false;
  uint32_t startedMs = 0u;
};

// RAM-only continuous eligibility. A false observation ends the interval;
// AP-active states may change between 3/4/5/6 without restarting it.
static inline bool driverMonitoringDisableDelayStepPure(
    DriverMonitoringDisableDelayPure &s, bool eligible, uint32_t nowMs) {
  if (!eligible) { s = {}; return false; }
  if (!s.tracking) {
    s.tracking = true;
    s.startedMs = nowMs;
  }
  if (!s.ready && uint32_t(nowMs - s.startedMs) >=
                      DRIVER_MONITORING_DISABLE_DELAY_MS_PURE) s.ready = true;
  return s.ready;
}

static inline bool r79DmsApplyFinalOverlayPure(uint8_t data[8], bool active) {
  if (!data || !active || (data[0] & 0x07u) != 1u) return false;
  const bool changed = (data[5] & 0x08u) != 0u;  // bit43
  data[5] &= (uint8_t)~0x08u;
  return changed;
}

static inline R79DmsStockDispositionPure r79DmsStockDispositionPure(
    bool mux1, bool dmsActive, bool r79Claimed, bool r79WorkPending) {
  if (!mux1) return R79_DMS_STOCK_NONE_PURE;
  if (r79Claimed) return R79_DMS_STOCK_R79_OWNED_PURE;
  if (dmsActive && !r79WorkPending) return R79_DMS_STOCK_DMS_ONLY_PURE;
  return R79_DMS_STOCK_NONE_PURE;
}
