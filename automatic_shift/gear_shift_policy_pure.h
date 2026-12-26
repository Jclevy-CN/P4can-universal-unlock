#pragma once
#include "gear_shift_pure.h"

// Saved speedBus is a physical port; observers use logical CHASSIS slot 1.
inline uint8_t gearShiftExpectedSpeedBus(bool yl) { return yl ? 2u : 1u; }
inline bool gearShiftSpeedBusSupported(bool yl, uint8_t physical) {
  return physical == gearShiftExpectedSpeedBus(yl);
}
inline uint8_t gearShiftSpeedLogicalBus(bool yl, uint8_t physical) {
  return gearShiftSpeedBusSupported(yl, physical) ? 1u : 255u;
}

// AUTO on Juniper must never infer a direction from V12 distances.
inline bool gearShiftVehiclePairOnly(bool juniper, gearshift::Protocol protocol) {
  return protocol == gearshift::Protocol::V13V14 ||
      (juniper && protocol == gearshift::Protocol::Auto);
}

inline gearshift::Protocol gearShiftEffectiveProtocol(bool juniper, gearshift::Protocol protocol) {
  return juniper ? gearshift::Protocol::V13V14 : protocol;
}

// Read-only interpretation from the Juniper source. The calibrated execution
// selector continues to use its existing relative-motion rule.
inline gearshift::Target gearShiftJuniperParkSteeringHint(int deltaDeci, int angleDeci, uint16_t thresholdDeg) {
  const int threshold = 10 * int(thresholdDeg);
  if (deltaDeci <= -threshold) return gearshift::Target::Drive;
  if (deltaDeci >= threshold) return gearshift::Target::Reverse;
  if (angleDeci <= -threshold) return gearshift::Target::Drive;
  if (angleDeci >= threshold) return gearshift::Target::Reverse;
  return gearshift::Target::None;
}
