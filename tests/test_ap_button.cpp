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

 LightingApButtonCoursePure c;
 lightingApButtonCourseObserve(c,true,true,100);assert(!c.running);
 lightingApButtonCourseObserve(c,true,false,200);
 lightingApButtonCourseObserve(c,true,true,300);assert(c.running);
 lightingApButtonCourseObserve(c,true,true,400);assert(c.running);
 lightingApButtonCourseObserve(c,true,false,500);
 lightingApButtonCourseObserve(c,true,true,600);assert(!c.running);
 lightingApButtonCourseObserve(c,true,false,700);
 lightingApButtonCourseObserve(c,true,true,800);assert(c.running);
 lightingApButtonCourseTick(c,false,801);assert(!c.running&&!c.idleSeen);
 lightingApButtonCourseObserve(c,true,true,802);assert(!c.running);
 // A long observation is not a permanent write override.
 lightingApButtonCourseObserve(c,true,false,900);
 lightingApButtonCourseObserve(c,true,true,1000);
 assert(!lightingApButtonCourseOutputAllowed(c,true,false,1000));
 lightingApButtonCourseFeedback(c,true);
 assert(lightingApButtonCourseOutputAllowed(c,true,true,1000));
 for(uint32_t t=1100;t<=3601000;t+=100)lightingApButtonCourseObserve(c,true,false,t);
 assert(c.running&&c.elapsedMs==3600000u);
 lightingApButtonCourseFeedback(c,false);
 assert(c.running&&c.relinquished&&!lightingApButtonCourseOutputAllowed(c,true,true,3601000));
 lightingApButtonCourseObserve(c,true,true,3601100);
 assert(!c.running);
 // A rollover within an active observation does not alter the state.
 c={};lightingApButtonCourseObserve(c,true,false,0xffffff00u);
 lightingApButtonCourseObserve(c,true,true,0xffffff80u);
 lightingApButtonCourseObserve(c,true,false,0x20u);
 assert(c.running&&c.elapsedMs==160u);
 lightingApButtonCourseTick(c,true,0x200u);assert(!c.running);
}
