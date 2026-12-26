#include <cassert>
#include "lighting/lighting_ap_button_pure.h"
int main(){
 LightingApButtonPure s;
 lightingApButtonObserve(s,true,true,100);assert(!s.candidate);
 lightingApButtonObserve(s,true,false,200);
 lightingApButtonObserve(s,true,true,300);assert(s.candidate);
 lightingApButtonTick(s,true,true,true,false,300,300);assert(!s.running);
 for(uint32_t t=400;t<=2800;t+=100)lightingApButtonObserve(s,true,true,t);
 lightingApButtonTick(s,true,true,true,false,2800,2800);assert(s.running);
 lightingApButtonTick(s,true,true,true,true,2800,2801);assert(!s.running);
 lightingApButtonTick(s,true,true,true,false,2802,2802);assert(!s.running);
 lightingApButtonObserve(s,true,false,2900);lightingApButtonObserve(s,true,true,3000);
 lightingApButtonObserve(s,true,false,3100);assert(!s.candidate);
 lightingApButtonObserve(s,true,true,3200);
 lightingApButtonTick(s,true,false,false,false,0,3551);assert(!s.candidate&&!s.idleSeen);
 lightingApButtonObserve(s,true,true,3600);assert(!s.candidate);
 lightingApButtonObserve(s,false,false,3700);assert(!s.sampleMs);
}
