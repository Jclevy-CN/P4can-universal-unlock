#include <cassert>
#include <cstring>
#include <initializer_list>
#include "lighting/lighting_reference_pure.h"
#include "lighting/lighting_ap_button_pure.h"
namespace baseline {
#include "fixtures/lighting_4_10/lighting_reference_pure.h"
}
int main(){
 LightingApInputPure input;
 assert(!lightingApInputButtonEdge(input,true,true,100)); // held at startup
 assert(!lightingApInputButtonEdge(input,true,false,200));
 assert(lightingApInputButtonEdge(input,true,true,300));
 assert(!lightingApInputButtonEdge(input,true,true,400));
 assert(!lightingApInputButtonEdge(input,true,false,500));
 assert(lightingApInputButtonEdge(input,true,true,600));
 assert(!lightingApInputButtonEdge(input,false,false,700));
 assert(!lightingApInputButtonEdge(input,true,true,800));
 assert(!lightingApInputButtonEdge(input,true,false,900));
 assert(!lightingApInputButtonEdge(input,true,true,1300)); // missing samples
 input={};assert(!lightingApInputButtonEdge(input,true,false,0xffffff80u));
 assert(lightingApInputButtonEdge(input,true,true,0x20u));
 // Equivalent physical gestures use exactly the same 4.10 latch and guard.
 LightingAp1RunPure stalk={},button={};input={};bool held=false;
 for(uint32_t t=100;t<=3601000;t+=100){
   const bool pressed=t==200||t==400||t==1000||t==1600;
   const bool edge=pressed&&!held;held=pressed;
   const bool buttonEdge=lightingApInputButtonEdge(input,true,pressed,t);
   lightingAp1RunStepPure(stalk,true,edge,true,t);
   lightingAp1RunStepPure(button,true,buttonEdge,true,t);
   assert(stalk.running==button.running&&stalk.lastEdgeMs==button.lastEdgeMs);
 }
 assert(stalk.running); // no fixed session timeout
 lightingAp1RunStepPure(stalk,false,false,true,3601100);
 lightingAp1RunStepPure(button,false,false,true,3601100);
 assert(!stalk.running&&!button.running);
 // Differential oracle: actual 4.10 source, including edge debounce and wrap.
 LightingAp1RunPure actual={};baseline::LightingAp1RunPure original={};
 const uint32_t times[]={0xffffff00u,0xffffff80u,0x10u,0x200u,0x500u,0x600u};
 for(bool auth:{false,true})for(bool quiet:{false,true})for(uint32_t t:times){
   assert(lightingAp1RunStepPure(actual,auth,true,quiet,t)==
     baseline::lightingAp1RunStepPure(original,auth,true,quiet,t));
   assert(actual.lastEdgeMs==original.lastEdgeMs);
 }
 LightingAp1PushPure retry={};baseline::LightingAp1PushPure oldRetry={};
 for(uint32_t t=100;t<10000;t+=10){
   const bool demand=t<8000,fresh=t%70!=0,lit=t>=4000&&t<4500,push=t<220;
   bool a=lightingAp1TopupDuePure(retry,demand,fresh,lit,push,100,t,0,nullptr);
   bool b=baseline::lightingAp1TopupDuePure(oldRetry,demand,fresh,lit,push,100,t,0,nullptr);
   assert(a==b&&retry.left==oldRetry.left&&retry.attempts==oldRetry.attempts&&retry.spent==oldRetry.spent);
   if(a&&t%30!=0){lightingAp1PushSentPure(retry);baseline::lightingAp1PushSentPure(oldRetry);}
 }
 for(uint32_t now:{200u,1600u,3200u})for(uint8_t f6=0;f6<4;f6++)for(uint8_t f5=0;f5<8;f5++){
   bool af,al,ac,bf,bl,bc;
   lightingBeamReportPure(now,150,f6,100,f5,af,al,ac,0x20,true);
   baseline::lightingBeamReportPure(now,150,f6,100,f5,bf,bl,bc,0x20,true);
   assert(af==bf&&al==bl&&ac==bc);
 }
 for(unsigned bits=0;bits<256;bits++){
   uint8_t a[8],b[8];memset(a,bits,8);memcpy(b,a,8);
   lightingApplyApForcedHighBeamPure(a,true,false);
   baseline::lightingApplyApForcedHighBeamPure(b,true,false);
   assert(memcmp(a,b,8)==0);
 }
}
