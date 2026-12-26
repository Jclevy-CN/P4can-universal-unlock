#include <cassert>
#include "../home_vehicle_status_pure.h"
using namespace gearhintv12live;
int main(){
  Inputs in;
  const uint32_t now=1000;
  auto out=homeVehicleFromInputsPure(in,now,true);
  assert(!out.gearValid&&!out.brakeValid&&!out.speedValid&&!out.steeringValid);
  for(auto &t:in.tracks){t.seen=true;t.valid=true;t.frame.dlc=8;t.frame.observedMs=now-1;}
  in.gear=1;in.driverBrake=1;in.speedCentiKph=0;in.wheelAngleDeci=-25;
  // 500 is the raw standstill speed.
  in.tracks[Speed].frame.data[1]=0x40;in.tracks[Speed].frame.data[2]=0x1f;
  out=homeVehicleFromInputsPure(in,now,true);
  assert(out.gearValid&&out.gear==1&&out.brakeValid&&out.brake==1&&out.speedValid&&out.speedCentiKph==0&&out.steeringValid&&out.steeringDeciDeg==-25);
  in.gear=4;in.driverBrake=2;in.speedCentiKph=-1234;
  out=homeVehicleFromInputsPure(in,now,true);
  assert(out.gear==4&&out.brake==2&&out.speedCentiKph==1234);
  in.gear=7;in.driverBrake=3;in.tracks[Speed].frame.data[1]=0xf0;in.tracks[Speed].frame.data[2]=0xff;in.tracks[Steering].frame.data[3]=0xc0;
  out=homeVehicleFromInputsPure(in,now,true);
  assert(!out.gearValid&&!out.brakeValid&&!out.speedValid&&!out.steeringValid);
  in.gear=1;in.driverBrake=0;
  assert(!homeVehicleFromInputsPure(in,now,true).brakeValid);
  in.driverBrake=1;in.tracks[Brake].valid=false;
  assert(!homeVehicleFromInputsPure(in,now,true).brakeValid);
  in.tracks[Brake].valid=true;
  out=homeVehicleFromInputsPure(in,now+kFreshMs,true);
  assert(!out.gearValid&&!out.brakeValid&&!out.speedValid&&!out.steeringValid);
  out=homeVehicleFromInputsPure(in,now,false);
  assert(!out.gearValid&&!out.brakeValid&&!out.speedValid&&!out.steeringValid);
  in.tracks[Gear].frame.observedMs=UINT32_MAX-10;
  assert(homeVehicleFromInputsPure(in,5,true).gearValid);
}
