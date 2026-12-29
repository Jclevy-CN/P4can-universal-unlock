#pragma once
#include <stdint.h>

// Single writer per task. Wall time includes preemption, excludes deliberate sleep.
struct TaskMetrics {
  uint32_t samples=0, lastUs=0, peakUs=0, maxGapUs=0, stackMin=0;
  uint64_t previousStart=0;
  static uint32_t bounded(uint64_t us){return us>UINT32_MAX?UINT32_MAX:uint32_t(us);}
  void record(uint64_t start,uint64_t end,uint32_t stack,bool measured){
    if(samples&&start>=previousStart){
      const auto gap=bounded(start-previousStart);
      if(gap>maxGapUs)maxGapUs=gap;
    }
    previousStart=start;
    lastUs=bounded(end>=start?end-start:0);
    if(lastUs>peakUs)peakUs=lastUs;
    if(measured)stackMin=stack;
    if(samples!=UINT32_MAX)++samples;
  }
};

#ifdef ARDUINO
struct TaskMonitor {
  TaskMetrics data;
  uint64_t nextStackUs=0;
  portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
  void finish(uint64_t start){
    const uint64_t now=esp_timer_get_time();
    const bool measure=now>=nextStackUs;
    const uint32_t stack=measure?uxTaskGetStackHighWaterMark(nullptr):0;
    if(measure)nextStackUs=now+5000000ULL;
    portENTER_CRITICAL(&mux);
    data.record(start,now,stack,measure);
    portEXIT_CRITICAL(&mux);
  }
  TaskMetrics snapshot(){
    portENTER_CRITICAL(&mux);
    const auto copy=data;
    portEXIT_CRITICAL(&mux);
    return copy;
  }
};
static TaskMonitor webMonitor,lightingMonitor,shiftMonitor;
#endif
