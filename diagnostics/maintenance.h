#pragma once
// Keep the reset intent separate from BLE-preserving reset and from all
// namespaces it clears. Only acknowledge completion after defaults read back.
static bool settingsResetMark(bool pending) {
  Preferences p;
  if(!p.begin("p4settings",false))return false;
  const bool ok=p.putBool("pending",pending)==1;
  p.end();
  return ok;
}
static bool settingsResetFinish(){
  const auto defaults=featureConfigV37DefaultsPure();
  return resetFirmwareSettingsPreserveProfileAndBle()&&
    featureConfigWriteSchema3Values(defaults)&&featureConfigSchema3ReadBackMatches(defaults)&&
    settingsResetMark(false);
}
static bool settingsResetRecover(){
  CheckedPreferences p;
  if(!p.begin("p4settings",true))return false;
  const bool pending=p.getBool("pending",false);
  const bool healthy=p.ok();p.end();
  return healthy&&(!pending||settingsResetFinish());
}

static const char *maintenanceFailure="";
static void maintenanceError(int code,const char *stage){
  maintenanceFailure=stage;
  String body;
  JsonWriterArduino j(body);
  j.boolean("ok",false);
  j.boolean("maintenance",canMaintenanceActive());
  j.boolean("canStopped",__atomic_load_n(&canMaintenanceStopped,__ATOMIC_ACQUIRE));
  j.boolean("txHeld",__atomic_load_n(&canTxAdministrativeHold,__ATOMIC_ACQUIRE));
  j.boolean("ready",__atomic_load_n(&canMaintenanceReady,__ATOMIC_ACQUIRE));
  j.string("stage",canMaintenanceStage());
  j.boolean("rebootRequired",canMaintenanceActive());
  j.string("error",stage);j.finish();
  server.send(code,"application/json",body);
}
static void httpMaintenanceStatus(){
  String body;
  JsonWriterArduino j(body);
  j.boolean("maintenance",canMaintenanceActive());
  j.boolean("canStopped",__atomic_load_n(&canMaintenanceStopped,__ATOMIC_ACQUIRE));
  j.boolean("txHeld",__atomic_load_n(&canTxAdministrativeHold,__ATOMIC_ACQUIRE));
  j.boolean("ready",__atomic_load_n(&canMaintenanceReady,__ATOMIC_ACQUIRE));
  j.string("stage",canMaintenanceStage());
  j.string("error",maintenanceFailure);
  j.boolean("bleEraseFailed",__atomic_load_n(&bleEraseFailed,__ATOMIC_ACQUIRE));
  j.u32("configAttempts",__atomic_load_n(&configtxn::attempts,__ATOMIC_RELAXED));
  j.u32("configMaxMs",__atomic_load_n(&configtxn::maxSaveMs,__ATOMIC_RELAXED));
  j.u32("configOver14ms",__atomic_load_n(&configtxn::overWindow,__ATOMIC_RELAXED));
  j.finish();
  server.sendHeader("Cache-Control","no-store");
  server.send(200,"application/json",body);
}
