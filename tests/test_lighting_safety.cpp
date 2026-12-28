#include <cassert>
#include "lighting/body_switch_arbiter.h"
#include "lighting/lighting_brake_state_pure.h"
#include "lighting/lighting_ap_button_pure.h"
int main(){
 BodySwitchArbiter a;
 assert(!bodySwitchAdmit(a,0,100,0,true,0));
 assert(!bodySwitchAdmit(a,1,100,0,true,1));
 assert(bodySwitchAdmit(a,1,100,0,true,0));
 bodySwitchDoorResult(a,true,true);
 assert(!bodySwitchAdmit(a,1,105,1,false,1));
 assert(bodySwitchAdmit(a,1,150,0,false,0));
 bodySwitchDoorResult(a,false,true);
 assert(!bodySwitchAdmit(a,1,151,1,false,1));
 assert(bodySwitchAdmit(a,1,155,1,false,1));
 assert(bodySwitchAdmit(a,2,156,1,false,1));
 assert(bodySwitchAdmit(a,2,161,0,true,0));
 bodySwitchDoorCancel(a);
 assert(bodySwitchAdmit(a,2,166,1,false,1));
 assert(bodySwitchAdmit(a,3,0xfffffffcu,0,true,0));
 bodySwitchDoorCancel(a);
 assert(bodySwitchAdmit(a,3,2,1,false,1));
 LightingBrakeSample esp,ibst;
 uint8_t e[8]={0,1,0x20,0x40};unsigned sum=0x46;for(int i=1;i<8;++i)sum+=e[i];e[0]=uint8_t(sum);
 uint8_t b[5]={0,0,2,0,0};
 lightingBrakeObserveEsp(esp,e,8,100);lightingBrakeObserveIbst(ibst,b,5,100);
 assert(lightingBrakeDecisionPure(esp,ibst,100,1,true,4,801).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,100,2,true,4,1000).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,100,1,true,2,1000).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,100,1,true,4,800).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,100,1,false,4,1000).requested);
 lightingBrakeObserveEsp(esp,e,8,350);assert(esp.ms==100);
 assert(!lightingBrakeDecisionPure(esp,ibst,401,1,true,4,1000).requested);
 b[2]=3;lightingBrakeObserveIbst(ibst,b,5,200);assert(!ibst.valid);
 b[2]=1;lightingBrakeObserveIbst(ibst,b,5,200);assert(lightingBrakeDecisionPure(esp,ibst,200,1,true,4,1000).requested);
 b[2]=2;lightingBrakeObserveIbst(ibst,b,5,300);assert(lightingBrakeDecisionPure(esp,ibst,300,1,true,4,1000).requested);
 lightingBrakeObserveIbst(ibst,b,4,300);assert(!ibst.valid);
 e[0]^=1;lightingBrakeObserveEsp(esp,e,8,350);assert(!esp.valid);
 // Either source, including short IBST frames, may report an applied pedal.
 lightingBrakeObserveIbst(ibst,b,3,400);
 LightingBrakeContext ctx;
 assert(!lightingBrakeDecisionPure(esp,ibst,400,1,true,4,2000,ctx).requested);
 ctx.lampOn[0]=true;ctx.lampMs[0]=400;
 assert(lightingBrakeDecisionPure(esp,ibst,400,1,true,4,2000,ctx).requested);
 ctx.accelValid=true;ctx.accelMs=400;ctx.accelX100=-449;
 assert(!lightingBrakeDecisionPure(esp,ibst,400,2,true,4,3500,ctx).requested);
 ctx.accelX100=-450;
 assert(!lightingBrakeDecisionPure(esp,ibst,400,2,true,4,3499,ctx).requested);
 assert(lightingBrakeDecisionPure(esp,ibst,400,2,true,4,3500,ctx).requested);
 ibst.ms=701;
 assert(!lightingBrakeDecisionPure(esp,ibst,701,2,true,4,3500,ctx).requested);
 ctx.holding=true;ctx.lastHardMs=0xffffff80u;
 ibst.ms=ctx.lastHardMs+1199u;ibst.pedal=LightingPedalState::Released;
 assert(lightingBrakeDecisionPure(esp,ibst,ibst.ms,2,true,4,800,ctx).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,ibst.ms+1,2,true,4,800,ctx).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,ibst.ms,2,true,4,799,ctx).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,ibst.ms,2,true,2,4000,ctx).requested);
 assert(!lightingBrakeDecisionPure(esp,ibst,ibst.ms,2,false,4,4000,ctx).requested);
}
