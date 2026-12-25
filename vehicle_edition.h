#pragma once
#include <stdint.h>
#include <string.h>

// Owner selection, independent of vehicle model, wiring and live AP state.
// Published once before CAN, BLE or Web tasks start.
enum class VehicleEdition : uint8_t { Unset=0, AP=1, EAP=2, FSD=3 };
static VehicleEdition vehicleEdition = VehicleEdition::Unset;
static inline const char *editionName(VehicleEdition e) {
  switch (e) {
    case VehicleEdition::AP: return "AP";
    case VehicleEdition::EAP: return "EAP";
    case VehicleEdition::FSD: return "FSD";
    default: return "";
  }
}
static inline VehicleEdition parseEdition(const char *value) {
  if (value && !strcmp(value, "AP")) return VehicleEdition::AP;
  if (value && !strcmp(value, "EAP")) return VehicleEdition::EAP;
  if (value && !strcmp(value, "FSD")) return VehicleEdition::FSD;
  return VehicleEdition::Unset;
}
static inline bool editionAllowsExtras() {
  return vehicleEdition == VehicleEdition::AP || vehicleEdition == VehicleEdition::EAP;
}

// Features that simulate capabilities already present on EAP and FSD.
static inline bool editionAllowsApOnly() {
  return vehicleEdition == VehicleEdition::AP;
}
