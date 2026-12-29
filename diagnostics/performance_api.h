#pragma once
// Called only when serving the memory section or a full diagnostic snapshot.
static void writeTaskPerformance(JsonWriterArduino &jw){
  const auto task=[&](const char *prefix,const TaskMetrics &m){
    char key[36];
    auto field=[&](const char *suffix,uint32_t value){
      snprintf(key,sizeof(key),"%s%s",prefix,suffix);
      jw.u32(key,value);
    };
    field("Samples",m.samples);
    if(!m.samples)return;
    field("LastUs",m.lastUs);
    field("PeakUs",m.peakUs);
    field("MaxGapUs",m.maxGapUs);
    field("StackMin",m.stackMin);
  };
  task("perfLighting",lightingMonitor.snapshot());
  task("perfShift",shiftMonitor.snapshot());
  task("perfWeb",webMonitor.snapshot());
  jw.u32("perfConfigPeakMs",__atomic_load_n(&configtxn::maxSaveMs,__ATOMIC_RELAXED));
  jw.u32("perfConfigOver14",__atomic_load_n(&configtxn::overWindow,__ATOMIC_RELAXED));
}
