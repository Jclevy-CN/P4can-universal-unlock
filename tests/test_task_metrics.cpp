#include <cassert>
#include "diagnostics/task_metrics.h"
int main(){
 TaskMetrics m;
 m.record(100,140,512,true);
 m.record(210,280,0,false);
 assert(m.samples==2&&m.peakUs==70&&m.maxGapUs==110&&m.stackMin==512);
 m.record(300,310,256,true);
 assert(m.peakUs==70&&m.lastUs==10&&m.stackMin==256);
 m.record(UINT64_C(1)<<34,UINT64_C(1)<<35,0,true);
 assert(m.peakUs==UINT32_MAX&&m.maxGapUs==UINT32_MAX&&m.stackMin==0);
 m.samples=UINT32_MAX;
 for(uint64_t i=0;i<1000000;++i)m.record(i*1000,i*1000+100,0,false);
 assert(m.samples==UINT32_MAX&&m.lastUs==100);
 static_assert(sizeof(TaskMetrics)<=32,"metrics must stay bounded");
}
