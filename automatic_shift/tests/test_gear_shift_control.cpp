#include "../gear_shift_lite.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace gearshift;

static void fill678(Template &t, uint32_t now, uint8_t counter=3) {
  uint8_t d[7]={};
  d[1]=counter; for(uint8_t i=2;i<7;++i)d[i]=i;
  d[0]=sum8(d+1,6,0x7E);
  memset(t.data,0,sizeof(t.data)); t.dlc=7; t.observedMs=now; t.count=kTemplateMinCount; t.seen=true;
  memcpy(t.data,d,sizeof(d));
}
static void fill229(Template &t, uint32_t now, uint8_t counter=3) {
  uint8_t d[8]={}; d[1]=counter; d[2]=1;
  d[0]=v12Checksum(0,counter);
  memset(t.data,0,sizeof(t.data)); t.dlc=3; t.observedMs=now; t.count=kTemplateMinCount; t.seen=true;
  memcpy(t.data,d,sizeof(d));
}
static SafetyInputs safe() {
  SafetyInputs s; s.gear=1; s.driverBrake=2; s.brakeApply=1; s.brakeLamp=1; s.accelerator=0;
  s.speedCentiKph=0; s.speedValid=true; s.leftFront=2; s.leftRear=2;
  s.rightFront=2; s.rightRear=2; s.trunk=2; s.buckle=2; s.brakeEpoch=1; s.brakeEpochValid=true; s.brakeEdge=true; return s;
}
static Config active229() {
  Config c; c.enabled=true; c.protocol=Protocol::V12; return c;
}
int main() {
  unsigned checks=0;
  Template v13; fill678(v13,1000); uint8_t d[8]; memcpy(d,v13.data,8);
  assert(editGear678(d,7,Target::Reverse)); assert(d[1]==0x24); assert(d[0]==sum8(d+1,6,0x7E)); ++checks;
  memcpy(d,v13.data,8); assert(!editGear678(d,7,Target::None)); ++checks;

  Template v12; fill229(v12,1000); memcpy(d,v12.data,8);
  assert(editGear229(d,3,Target::Drive)); assert((d[1]>>4)==4); assert((d[1]&15)==4);
  assert(d[0]==v12Checksum(4,4)); assert((d[2]&3)==0); ++checks;
  d[0]^=1; assert(!validTemplate229(d,3)); ++checks;

  BrakeEpochTracker brake; assert(brake.epoch()==0 && !brake.armed(true)); ++checks;
  brake.update(true); assert(brake.epoch()==0 && !brake.armed(true)); ++checks;
  brake.update(false); assert(brake.releaseSeen() && !brake.armed(false)); ++checks;
  brake.update(true); assert(brake.epoch()==1 && brake.armed(true)); ++checks;
  brake.update(true); assert(brake.epoch()==1 && brake.armed(true)); ++checks;
  brake.update(false); brake.update(true); assert(brake.epoch()==2 && brake.armed(true)); ++checks;

  TemplateObserver obs; uint8_t bad[8]={}; bad[0]=1; bad[1]=3;
  obs.observe(1,0x229,3,false,false,bad,100); assert(!obs.v12.seen); ++checks;
  for(uint32_t i=0;i<kTemplateMinCount;++i) obs.observe(0,0x229,3,false,false,v12.data,1000+i);
  assert(obs.v12.count==kTemplateMinCount && templateReady(obs.v12,1100)); ++checks;

  Config cfg=active229(); assert(gearshift::configValid(cfg)); ++checks;
  assert(cfg.cooldownMs==200&&cfg.parkConfirmDeg==15&&
         cfg.driveReverseConfirmDeg==30&&cfg.obstacleThresholdCm==60); ++checks;
  cfg.obstacleThresholdCm=500; assert(!gearshift::configValid(cfg)); ++checks;
  cfg.obstacleThresholdCm=100; assert(gearshift::configValid(cfg)); ++checks;
  Decision decision{true,Target::Reverse,"TEST"};
  SafetyInputs in=safe(); LiteExecutionEngine engine; TemplateObserver templates; fill229(templates.v12,1000);
  {
    Config automatic=cfg; automatic.protocol=Protocol::Auto;
    auto restricted=engine.service(1000,true,in,automatic,decision,templates,Protocol::V13V14);
    assert(!restricted.send && restricted.reason==Deny::ProfileUnavailable);++checks;
    auto ambiguous=templates; fill678(ambiguous.v13V14,1000);
    restricted=engine.service(1000,true,in,automatic,decision,ambiguous,Protocol::V13V14);
    assert(!restricted.send && restricted.reason==Deny::TemplateAmbiguous);++checks;
    assert(engine.state.sends==0);++checks;
  }
  in.brakeApply=0; auto blocked=engine.service(1000,true,in,cfg,decision,templates);
  assert(!blocked.send && blocked.reason==Deny::BrakeInvalid); ++checks;
  // Model Y Juniper reports driver state 2 with apply=0. Only that runtime
  // profile clears brakeApplyRequired; a stale apply signal still fails closed.
  in.brakeApplyRequired=false;
  auto juniper=engine.service(1001,true,in,cfg,decision,templates);
  assert(juniper.send && juniper.reason==Deny::Ready); ++checks; engine.reset();
  in.brakeApply=-1; blocked=engine.service(1002,true,in,cfg,decision,templates);
  assert(!blocked.send && blocked.reason==Deny::BrakeInvalid); ++checks;
  in=safe(); in.buckle=0; cfg.requireSeatbelt=true;
  blocked=engine.service(1000,true,in,cfg,decision,templates);
  assert(blocked.reason==Deny::BuckleOff); ++checks;
  cfg.requireSeatbelt=false;
  blocked=engine.service(1000,true,in,cfg,decision,templates);
  assert(blocked.send && blocked.reason==Deny::Ready); ++checks; engine.reset(); // disabled belt no longer blocks

  in=safe(); auto sent=engine.service(1000,true,in,cfg,decision,templates);
  assert(sent.send && sent.canId==0x229 && sent.dlc==3 && sent.reason==Deny::Ready); ++checks;
  assert(engine.state.lastCanId == sent.canId); ++checks;
  auto wait=engine.service(1010,true,in,cfg,decision,templates);
  assert(!wait.send && wait.reason==Deny::WaitConfirm); ++checks;
  in.gear=2; auto done=engine.service(1020,true,in,cfg,decision,templates);
  assert(done.reason==Deny::ConfirmedSameGear && engine.state.state==ExecutionState::Confirmed); ++checks;
  auto suppressed=engine.service(1030,true,in,cfg,decision,templates);
  assert(!suppressed.send); ++checks;

  in.gear=4; decision.target=Target::Reverse; LiteExecutionEngine timeout; TemplateObserver late=templates; fill229(late.v12,1000);
  sent=timeout.service(1000,true,in,cfg,decision,late); assert(sent.send); ++checks;
  auto timedOut=timeout.service(1000+kConfirmTimeoutMs+1,true,in,cfg,decision,late);
  assert(timedOut.reason==Deny::ConfirmTimeout); ++checks;
  auto noRetry=timeout.service(3000,true,in,cfg,decision,late);
  assert(!noRetry.send); ++checks;

  in.gear=4; decision.target=Target::Reverse; ++in.brakeEpoch;
  fill229(late.v12,4002);
  auto rearmed=timeout.service(4002,true,in,cfg,decision,late);
  assert(rearmed.send && rearmed.target==Target::Reverse); ++checks;

  LiteExecutionEngine chain; in.gear=4; decision.target=Target::Reverse;
  sent=chain.service(1000,true,in,cfg,decision,templates); assert(sent.send); ++checks;
  in.gear=2; done=chain.service(1010,true,in,cfg,decision,templates); assert(done.reason==Deny::ConfirmedSameGear); ++checks;
  decision.target=Target::Drive;
  auto sameBrakeReverse=chain.service(1100,true,in,cfg,decision,templates);
  assert(!sameBrakeReverse.send && sameBrakeReverse.reason==Deny::BrakeActionUsed); ++checks;
  fill229(templates.v12,2511);
  auto noCooldownRearm=chain.service(1010+(cfg.cooldownMs>kRetryCooldownMs?cfg.cooldownMs:kRetryCooldownMs)+1,true,in,cfg,decision,templates);
  assert(!noCooldownRearm.send && noCooldownRearm.reason==Deny::BrakeActionUsed); ++checks;
  ++in.brakeEpoch;
  auto newBrake=chain.service(2512,true,in,cfg,decision,templates);
  assert(newBrake.send && newBrake.target==Target::Drive); ++checks;

  // Returning to P under the same brake press cannot rearm. A release/press
  // edge and cooldown are both required for the next P→R/P→D request.
  in.gear=4; decision.target=Target::Reverse;
  auto driveConfirmed=chain.service(2513,true,in,cfg,decision,templates);
  assert(driveConfirmed.reason==Deny::ConfirmedSameGear); ++checks;
  in.gear=1;
  auto parkSameBrake=chain.service(2514,true,in,cfg,decision,templates);
  assert(!parkSameBrake.send && parkSameBrake.reason==Deny::BrakeActionUsed); ++checks;
  ++in.brakeEpoch; fill229(templates.v12,4014);
  auto parkNewBrake=chain.service(4014,true,in,cfg,decision,templates);
  assert(parkNewBrake.send && parkNewBrake.target==Target::Reverse); ++checks;

  // Toggling execution off/on cannot bypass the consumed brake epoch.
  in.gear=2; done=chain.service(4015,true,in,cfg,decision,templates); assert(done.reason==Deny::ConfirmedSameGear); ++checks;
  decision.target=Target::Drive; cfg.enabled=false; chain.service(4016,true,in,cfg,decision,templates);
  cfg.enabled=true; auto toggleBypass=chain.service(4017,true,in,cfg,decision,templates);
  assert(!toggleBypass.send && toggleBypass.reason==Deny::BrakeActionUsed); ++checks;

  // Invalid telemetry cannot manufacture another release/press edge.
  brake.update(false,false);brake.update(true);assert(!brake.armed(true));++checks;
  brake.update(false);brake.update(true);assert(brake.armed(true));++checks;
  assert(strcmp(denyName(Deny::Ready),"READY")==0);++checks;
  assert(strcmp(denyName(Deny::Disabled),"DISABLED")==0);++checks;
  in=safe();cfg=active229();in.speedCentiKph=801;
  assert(safetyDeny(in,cfg)==Deny::Moving);++checks;
  in.speedCentiKph=1001;
  assert(safetyDeny(in,cfg)==Deny::HardSpeedCut);++checks;
  { // Missing lamp blocks the initial P request; valid feedback permits bounded repeats.
    LiteExecutionEngine one;TemplateObserver t;auto sample=safe();auto active=active229();
    fill229(t.v12,7000);Decision target{true,Target::Drive,"TEST"};sample.brakeLamp=-1;
    assert(!one.service(7000,true,sample,active,target,t).send);++checks;
    sample.brakeLamp=1;assert(one.service(7000,true,sample,active,target,t).send);++checks;
    sample.brakeEdge=false;
    for(uint32_t now=7010;now<7090;now+=10) { auto repeat=one.service(now,true,sample,active,Decision{},t); assert(repeat.send == (now%20==0)); }
    ++checks;
  }
  {LiteExecutionEngine denied;TemplateObserver t;auto sample=safe();auto active=active229();
    active.brakeBypass=true;sample.driverBrake=0;sample.brakeEpochValid=false;
    fill229(t.v12,7000);Decision target{true,Target::Drive,"TEST"};
    assert(!denied.service(7000,true,sample,active,target,t).send);++checks;
  }
  // Both wire protocols repeat only P-origin actions, with existing safety gates.
  for(int protocol=0;protocol<2;++protocol) {
    LiteExecutionEngine burst; TemplateObserver t; auto s=safe(); auto c=active229();
    c.protocol=protocol?Protocol::V13V14:Protocol::V12;
    Decision d{true,Target::Drive,"TEST"};
    if(protocol) fill678(t.v13V14,9000); else fill229(t.v12,9000);
    ExecutionEngine upstream;
    auto compare=[&](uint32_t now, const Decision &candidate){
      const auto ref=upstream.service(now,true,s,c,candidate,t);
      const auto actual=burst.service(now,true,s,c,candidate,t);
      assert(ref.send==actual.send && ref.reason==actual.reason && ref.canId==actual.canId &&
             ref.dlc==actual.dlc && ref.target==actual.target && !memcmp(ref.data,actual.data,ref.dlc));
      return actual;
    };
    auto first=compare(9000,d); assert(first.send);
    s.brakeEdge=false;
    assert(!compare(9019,{}).send);
    for(unsigned n=1;n<=kParkMaxBursts;++n) {
      uint32_t now=9000+n*kParkBurstIntervalMs;
      if(protocol) fill678(t.v13V14,now); else fill229(t.v12,now);
      auto again=compare(now,{});
      assert(again.send && again.canId==first.canId && again.target==Target::Drive);
      assert(protocol ? again.data[0]==sum8(again.data+1,6,0x7E) :
          validTemplate229(again.data,again.dlc));
    }
    assert(!compare(10020,{}).send);
    auto timeout=compare(10500,{});
    assert(!timeout.send && timeout.reason==Deny::ConfirmTimeout);
    LiteExecutionEngine confirmed; s=safe();
    if(protocol) fill678(t.v13V14,11000); else fill229(t.v12,11000);
    assert(confirmed.service(11000,true,s,c,d,t).send);
    s.gear=4; auto done=confirmed.service(11020,true,s,c,{},t);
    assert(!done.send && done.reason==Deny::ConfirmedSameGear);
    LiteExecutionEngine dr; s=safe(); s.gear=2;
    if(protocol) fill678(t.v13V14,12000); else fill229(t.v12,12000);
    assert(dr.service(12000,true,s,c,d,t).send);
    s.brakeEdge=false; assert(!dr.service(12020,true,s,c,{},t).send);
    ++checks;
  }
  for(int scenario=0;scenario<5;++scenario) {
    LiteExecutionEngine pending; TemplateObserver t; auto s=safe(); auto c=active229();
    fill229(t.v12,13000); Decision d{true,Target::Drive,"TEST"};
    assert(pending.service(13000,true,s,c,d,t).send); s.brakeEdge=false;
    if(scenario==0) s.leftFront=1;
    if(scenario==1) s.buckle=1;
    if(scenario==2) s.accelerator=1;
    if(scenario==3) s.speedCentiKph=1001;
    if(scenario==4) s.gear=2;
    assert(!pending.service(13020,true,s,c,{},t).send);
    assert(pending.state.state==ExecutionState::Failed); ++checks;
  }
  // Pending P retry is cancelled on invalid physical brake/speed evidence.
  for(int scenario=0;scenario<4;++scenario){
    LiteExecutionEngine pending;TemplateObserver t;auto sample=safe();sample.brakeLamp=1;
    auto active=active229();fill229(t.v12,7000);
    Decision target{true,Target::Drive,"TEST"};
    assert(pending.service(7000,true,sample,active,target,t).send);
    if(scenario==0){sample.driverBrake=1;sample.brakeEpochValid=false;}
    if(scenario==1)sample.speedValid=false;
    if(scenario==2)sample.brakeLamp=-1;
    if(scenario==3)t.v12={};
    sample.brakeEdge=false;
    assert(!pending.service(7040,true,sample,active,Decision{},t).send);
    assert(pending.state.state==ExecutionState::Failed);++checks;
  }
  // Gear changes revoke the candidate; pending confirmation must still finish.
  LiteExecutionEngine confirmWithoutCandidate;in=safe();fill229(templates.v12,5000);
  assert(confirmWithoutCandidate.service(5000,true,in,cfg,decision,templates).send);++checks;
  in.gear=static_cast<int>(decision.target);
  auto confirmed=confirmWithoutCandidate.service(5010,true,in,cfg,Decision{},templates);
  assert(confirmed.reason==Deny::ConfirmedSameGear&&confirmWithoutCandidate.state.confirmations==1);++checks;
  // Brake-held manual steering may trigger after the press edge. It still
  // consumes the same brake epoch and cannot issue a second request.
  {LiteExecutionEngine heldAuthorize;TemplateObserver templatesHeld;in=safe();cfg=active229();
    fill229(templatesHeld.v12,6000);in.brakeEdge=false;
    Decision heldDecision{true,Target::Reverse,"DR_STEERING",true};
    auto sent=heldAuthorize.service(6000,true,in,cfg,heldDecision,templatesHeld);
    assert(sent.send&&heldAuthorize.state.brakeEpoch==in.brakeEpoch);++checks;
    auto repeat=heldAuthorize.service(6010,true,in,cfg,heldDecision,templatesHeld);
    assert(!repeat.send&&repeat.reason==Deny::WaitConfirm);++checks;
  }
  // A failed final gate cannot execute later during the same held pedal.
  {LiteExecutionEngine held;TemplateObserver missing;in=safe();cfg=active229();
    auto denied=held.service(6000,true,in,cfg,decision,missing);
    assert(!denied.send&&denied.reason==Deny::TemplateMissing);++checks;
    fill229(missing.v12,6010);in.brakeEdge=false;
    denied=held.service(6010,true,in,cfg,decision,missing);
    assert(!denied.send&&denied.reason==Deny::BrakeNotArmed);++checks;
    ++in.brakeEpoch;in.brakeEdge=true;
    assert(held.service(6020,true,in,cfg,decision,missing).send);++checks;
  }
  // The normal successful-action cooldown follows the user's 1000ms input.
  {LiteExecutionEngine smooth;in=safe();cfg=active229();fill229(templates.v12,7000);
    assert(smooth.service(7000,true,in,cfg,decision,templates).send);++checks;
    in.gear=static_cast<int>(decision.target);
    smooth.service(7010,true,in,cfg,{},templates);
    in.gear=1;++in.brakeEpoch;fill229(templates.v12,8000);
    assert(smooth.service(8000,true,in,cfg,decision,templates).send);++checks;
  }
  // All previous persisted record sizes migrate with safe new-field defaults;
  // Unlock-more v5 fields round-trip, while v4 extension bytes are retained in
  // the target-only v6 wrapper.
  {Config old=active229();old.steeringFallback=true;old.parkSteeringFallback=true;old.hardCutSpeedKph=12;
    old.parkSideThresholdCm=75;old.parkRearDeltaCm=350;old.brakeBypass=true;old.shiftLimit=4;
    old.scrollEnabled=true;old.scrollBrakeAuth=true;old.scrollLP=1;old.scrollLN=2;
    old.scrollRP=3;old.scrollRN=4;old.pressParkMode=2;
    uint8_t bytes[kConfigV5Size]={};Config loaded;
    assert(serializeConfig(old,bytes)==kConfigV5Size && bytes[0]==5);++checks;
    assert(deserializeConfig(bytes,kConfigV5Size,loaded)&&loaded.brakeBypass&&loaded.shiftLimit==4&&
           loaded.scrollEnabled&&loaded.scrollBrakeAuth&&loaded.scrollLP==1&&loaded.scrollLN==2&&
           loaded.scrollRP==3&&loaded.scrollRN==4&&loaded.pressParkMode==2&&
           loaded.parkSideThresholdCm==75&&loaded.parkRearDeltaCm==350);++checks;
    Config extended=old;extended.hasV4Extension=true;
    uint8_t small[kConfigV5Size]={};assert(serializeConfig(extended,small)==0 && small[0]==0);++checks;

    uint8_t legacy4[kConfigV4Size]={};memcpy(legacy4,bytes,24);legacy4[0]=4;
    legacy4[24]=1;legacy4[25]=2;legacy4[26]=3;legacy4[27]=0;
    assert(deserializeConfig(legacy4,kConfigV4Size,loaded)&&loaded.enabled&&loaded.hasV4Extension);++checks;
    uint8_t saved[kConfigV6Size]={};assert(serializeConfig(loaded,saved)==kConfigV6Size&&saved[0]==6&&
      saved[32]==1&&saved[33]==2&&saved[34]==3&&saved[26]==0&&saved[27]==1);++checks;
    assert(deserializeConfig(saved,kConfigV6Size,loaded)&&loaded.hasV4Extension&&loaded.v4Extension[2]==3);++checks;
    legacy4[27]=1;assert(!deserializeConfig(legacy4,sizeof(legacy4),loaded));++checks;

    memcpy(bytes, saved, 24);bytes[0]=3;bytes[24]=1;assert(!deserializeConfig(bytes,kConfigV3Size,loaded));++checks;
    serializeConfig(old,bytes);bytes[20]=9;assert(!deserializeConfig(bytes,kConfigV5Size,loaded));++checks;
    serializeConfig(old,bytes);bytes[22]=bytes[23]=0;assert(!deserializeConfig(bytes,kConfigV5Size,loaded));++checks;
    serializeConfig(old,bytes);bytes[28]=0x0C;assert(!deserializeConfig(bytes,kConfigV5Size,loaded));++checks;
    serializeConfig(old,bytes);bytes[29]=0x09;assert(!deserializeConfig(bytes,kConfigV5Size,loaded));++checks;

    // Historical records have zero reserved bytes at offsets 20 and 21.
    uint8_t legacy22[kConfigV4Size]={};memcpy(legacy22,bytes,22);legacy22[0]=2;legacy22[20]=legacy22[21]=0;
    assert(deserializeConfig(legacy22,22,loaded)&&loaded.hardCutSpeedKph==12&&loaded.parkSteeringFallback);++checks;
    assert(loaded.enabled);++checks;
    assert(loaded.parkSideThresholdCm==30&&loaded.parkRearDeltaCm==180&&!loaded.hasV4Extension&&
           !loaded.brakeBypass&&loaded.shiftLimit==1&&!loaded.scrollEnabled&&!loaded.pressParkMode);++checks;
    uint8_t legacy20[kConfigV4Size]={};memcpy(legacy20,legacy22,20);legacy20[0]=1;legacy20[18]=legacy20[19]=0;
    assert(deserializeConfig(legacy20,20,loaded)&&loaded.steeringFallback&&loaded.hardCutSpeedKph==10&&!loaded.parkSteeringFallback);++checks;
    assert(!loaded.enabled);++checks;
    legacy20[17]=0;
    assert(deserializeConfig(legacy20,18,loaded)&&!loaded.steeringFallback);++checks;
    legacy20[15]=0;
    assert(deserializeConfig(legacy20,16,loaded)&&loaded.obstacleThresholdCm==60);++checks;
    for(size_t size=0;size<16;++size){assert(!deserializeConfig(legacy20,size,loaded));++checks;}
    legacy22[0]=2;legacy22[18]=7;assert(!deserializeConfig(legacy22,22,loaded));++checks;
    legacy22[18]=12;legacy22[19]=2;assert(!deserializeConfig(legacy22,22,loaded));++checks;
    legacy22[19]=1;legacy22[5]=3;assert(!deserializeConfig(legacy22,22,loaded));++checks;
    assert(!deserializeConfig(nullptr,22,loaded));++checks;
    legacy22[5]=0;legacy22[0]=1;legacy22[15]=60;
    assert(deserializeConfig(legacy22,22,loaded)&&!loaded.enabled&&loaded.parkSteeringFallback);++checks;
    serializeConfig(old,bytes);assert(!deserializeConfig(bytes,20,loaded));++checks;
  }
  printf("PASS: %u gear-shift encoder/template/interlock checks; bounded P repeats and no D/R loop\n",checks);
}
