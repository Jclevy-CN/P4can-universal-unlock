#pragma once
#include "vehicle_profile.h"
#include "config_transaction.h"

// A committed record implies universal initialization and acknowledgement of
// the migration notice. Old per-field keys are read only on pre-transaction boots.
static constexpr configtxn::Keys profileKeys{"profileA", "profileB", "profileCommit"};
struct VehicleProfileRecord {
  uint8_t id, topology, turn;
};

static configtxn::Result vehicleProfileReadRecord(VehicleProfileRecord &out) {
  uint8_t data[4] = {};
  size_t length = 0;
  const auto result = configtxn::load(VEHICLE_PROFILE_NAMESPACE, profileKeys,
                                      data, sizeof(data), length);
  if (result != configtxn::Result::Valid) return result;
  if (length != sizeof(data) || data[0] != 1 ||
      !vehicleProfileTurnValid(data[1], data[2], data[3])) return configtxn::Result::Fault;
  out = {data[1], data[2], data[3]};
  return configtxn::Result::Valid;
}

static bool vehicleProfileSave(uint8_t id, uint8_t topology, uint8_t turn) {
  if (!vehicleProfileTurnValid(id, topology, turn)) return false;
  const uint8_t data[] = {1, id, topology, turn};
  if (!configtxn::save(VEHICLE_PROFILE_NAMESPACE, profileKeys, data, sizeof(data))) return false;
  VehicleProfileRecord check = {};
  return vehicleProfileReadRecord(check) == configtxn::Result::Valid &&
         check.id == id && check.topology == topology && check.turn == turn;
}
