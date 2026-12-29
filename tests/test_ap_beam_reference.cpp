#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <random>
namespace upstream {
#include "lighting_reference_pure.h"
}
struct LightingTemplate {bool valid,sent;uint32_t ms,sentMs;uint8_t data[8],last[8];};
#include "lighting/lighting_ap_beam.h"
// Compile with the pinned AmenYang lighting/ directory on the include path.
// Compare externally observable decisions, including millis() wrap.
int main(){
 std::mt19937 rng(732);
 ApBeam b{};upstream::LightingAp1RunPure r{};
 upstream::LightingAp1PushPure u{};
 uint32_t now=0xffff0000;
 for(int i=0;i<100000;i++){
   now+=rng()%51;
   bool en=rng()%90!=0,edge=rng()%8==0;
   b.step(en,edge,now);
   upstream::lightingAp1RunStepPure(r,en,edge,true,now);
   assert(r.running==b.running);
   if(rng()%20==0){b.lampMs=now;b.lamp=rng()%4;}
   if(rng()%20==0){b.mirrorMs=now;b.mirrorLit=rng()%2;}
   bool lit,f,l,c;
   bool fresh=b.report(now,lit);
   upstream::lightingBeamReportPure(now,b.lampMs,b.lamp,b.mirrorMs,0,f,l,c,b.mirrorLit?0x20:0,b.mirrorMs!=0);
   assert(fresh==f&&lit==l);
   if(rng()%40==0)b.push=now;
   if(!r.running){u={};continue;}
   bool ref=(f||u.left)&&upstream::lightingAp1TopupDuePure(u,true,f,l,apBeamRecent(now,b.push,119),b.push,now,0,nullptr);
   assert(ref==b.train.due(now,fresh,lit,b.push));
   if(ref&&rng()%5){upstream::lightingAp1PushSentPure(u);--b.train.left;}
   assert(u.left==b.train.left&&u.attempts==b.train.attempts&&u.spent==b.train.spent);
   uint8_t a[8],d[8];for(auto &x:a)x=rng();memcpy(d,a,8);
   upstream::lightingApplyApForcedHighBeamPure(a,lit,true);
   if(lit&&!(a[0]&3))a[0]|=1;
   apBeamBody(d,lit);assert(!memcmp(a,d,8));
 }
 puts("PASS 100000 reference steps");
}
