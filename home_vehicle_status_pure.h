#pragma once
#include "automatic_shift/gear_hint_v12_live_pure.h"

// Read-only projection of already validated CAN observations. No feature
// enable/config state is used and no decision/authorization is produced.
struct HomeVehicleStatusPure {
  bool gearValid=false, brakeValid=false, speedValid=false, steeringValid=false;
  int gear=0, brake=0, speedCentiKph=0, steeringDeciDeg=0;
};

static inline HomeVehicleStatusPure homeVehicleFromInputsPure(
    const gearhintv12live::Inputs &in, uint32_t now, bool sourceReady) {
  HomeVehicleStatusPure out;
  if(!sourceReady) return out;
  out.gearValid=gearhintv12live::freshTrack(in.tracks[gearhintv12live::Gear],now)
      && in.gear>=1 && in.gear<=4;
  out.brakeValid=gearhintv12live::freshTrack(in.tracks[gearhintv12live::Brake],now)
      && (in.driverBrake==1 || in.driverBrake==2);
  out.speedValid=gearhintv12live::freshTrack(in.tracks[gearhintv12live::Speed],now)
      && gearhintv12live::speedRaw(in.tracks[gearhintv12live::Speed].frame.data)!=4095;
  out.steeringValid=gearhintv12live::validSteering(in,now);
  out.gear=in.gear; out.brake=in.driverBrake;
  out.speedCentiKph=in.speedCentiKph<0?-in.speedCentiKph:in.speedCentiKph;
  out.steeringDeciDeg=in.wheelAngleDeci;
  return out;
}
