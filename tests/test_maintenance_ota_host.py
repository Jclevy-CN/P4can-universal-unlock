"""Run production maintenance and OTA handlers with fake CAN, NVS and Update."""
from pathlib import Path
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[1]
read=lambda path:(ROOT/path).read_text()
runtime=read("can_runtime.h")
maintenance=runtime[runtime.index("static bool prepareCanForMaintenance() {"):runtime.index("static void restartP4CanSafely() {", runtime.index("static bool prepareCanForMaintenance() {"))]
web=read("web_api.h")
ota=web[web.index("static void otaRecordFailure"):web.index("static uint8_t researchCaptureParseSlot")]
states=read("vehicle_logic.h")
states=states[states.index("static volatile bool     otaInProgress"):]
code=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
using String=std::string;
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
#define UPDATE_SIZE_UNKNOWN 0
static uint32_t clockMs=100;
static uint32_t millis(){return clockMs;}
static void delay(uint32_t n){clockMs+=n;}
static void vTaskDelay(uint32_t n){delay(n);}
static bool canMaintenanceRequested=false, canMaintenancePreparing=false,
 canMaintenanceSupervisorParked=false, canMaintenanceStopped=false,
 canMaintenanceReady=false, canMaintenanceObservedCanRuntime=false, canTxAdministrativeHold=false;
static const char *canMaintenanceFailureStage="";
static int canSupervisorHandle=0,canTaskNativeAHandle=0,canTaskTwaiHandle=0,canTxBarrierMutex=1;
static bool canTaskNativeAQuiesced=false,canTaskTwaiQuiesced=false;
static bool nativeAReady=true,twaiReady=true,p4CanOnline[3]={true,true,true},p4CanExtraFresh=true;
static bool barrierAvailable=true,stopAvailable=true,settingsAvailable=true;
static unsigned stops=0,persist=0,quiesce=0,invalidations=0,restarts=0;
static int xTaskGetCurrentTaskHandle(){return 999;}
static int xSemaphoreTake(int,int){assert(canTxAdministrativeHold);return barrierAvailable?pdTRUE:0;}
static void xSemaphoreGive(int){}
static int p4CanBusB(){return 1;}
static bool p4CanStopAll(){assert(canTxAdministrativeHold);++stops;return stopAvailable;}
static void invalidateCanTxStateForFullRecovery(){++invalidations;}
static void canBusOffPersistenceService(uint32_t){assert(canMaintenanceStopped);++persist;}
static bool preheatSettingsQuiesceForMaintenance(){assert(canMaintenanceStopped&&canTxAdministrativeHold);++quiesce;return settingsAvailable;}
static bool canMaintenanceActive(){return canMaintenanceRequested;}
static void restartP4CanSafely(){assert(canMaintenanceReady);++restarts;}
struct JsonWriterArduino{JsonWriterArduino(String&){}void boolean(const char*,bool){}void string(const char*,const char*){}void u32(const char*,uint32_t){}void finish(){}};
enum{UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END,UPLOAD_FILE_ABORTED};
struct HTTPUpload{int status=0;uint32_t currentSize=0,totalSize=0;uint8_t buf[8]={};};
struct FakeServer{HTTPUpload up;int status=0;HTTPUpload&upload(){return up;}FakeServer&client(){return *this;}void setTimeout(int){}void sendHeader(const char*,const char*){}void send(int code,const char*,const String&){status=code;}} server;
struct FakeUpdate{bool beginOk=true,writeOk=true,endOk=true;unsigned begins=0,writes=0,ends=0,aborts=0;bool begin(unsigned){++begins;return beginOk;}size_t write(uint8_t*,size_t n){++writes;return writeOk?n:0;}bool end(bool){++ends;return endOk;}void abort(){++aborts;}uint8_t getError(){return 1;}const char*errorString(){return "mock error";}} Update;
'''
code+=maintenance+states+ota+r'''
static void event(int status,uint32_t n=0,uint32_t total=0){server.up.status=status;server.up.currentSize=n;server.up.totalSize=total;httpOtaUpload();}
int main(){
 barrierAvailable=false;
 assert(!prepareCanForMaintenance()&&canTxAdministrativeHold&&canMaintenanceRequested&&!canMaintenanceStopped&&!stops);
 assert(!strcmp(canMaintenanceFailureStage,"tx-barrier-timeout"));
 barrierAvailable=true;canSupervisorHandle=1;
 assert(!prepareCanForMaintenance()&&!stops&&canTxAdministrativeHold);
 canMaintenanceSupervisorParked=true;canTaskNativeAHandle=2;
 assert(!prepareCanForMaintenance()&&!stops);
 canTaskNativeAQuiesced=true;stopAvailable=false;
 assert(!prepareCanForMaintenance()&&!canMaintenanceStopped&&stops==1);
 stopAvailable=true;settingsAvailable=false;
 assert(!prepareCanForMaintenance()&&canMaintenanceStopped&&!canMaintenanceReady&&stops==2&&persist==1&&quiesce==1);
 assert(!strcmp(canMaintenanceFailureStage,"settings-quiesce-failed"));
 event(UPLOAD_FILE_START);assert(otaError&&!Update.begins);httpOtaFinish();assert(server.status==500&&!otaRecoveryPending);
 assert(stops==2&&persist==1);
 settingsAvailable=true;
 assert(prepareCanForMaintenance()&&canMaintenanceReady&&stops==2&&persist==1);
 Update.beginOk=false;event(UPLOAD_FILE_START);httpOtaFinish();
 assert(otaError&&!otaInProgress&&otaRecoveryPending&&server.status==500&&!Update.ends);
 Update.beginOk=true;
 event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,8);
 assert(!Update.ends&&otaInProgress&&!otaSuccess); // end of part is not end of request
 otaServiceAfterClient();assert(otaError&&!otaInProgress&&otaRecoveryPending&&Update.aborts==1&&!Update.ends);
 event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,8);
 event(UPLOAD_FILE_ABORTED,0,8);httpOtaFinish();assert(server.status==500&&!otaSuccess&&!Update.ends);
 event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_START);httpOtaFinish();assert(server.status==500&&!Update.ends);
 event(UPLOAD_FILE_START);Update.writeOk=false;event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,8);httpOtaFinish();
 assert(!otaSuccess&&otaRecoveryPending&&!Update.ends);Update.writeOk=true;
 event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,7);httpOtaFinish();assert(!Update.ends&&otaRecoveryPending);
 event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,8);Update.endOk=false;httpOtaFinish();
 assert(Update.ends==1&&otaError&&otaRecoveryPending&&!otaInProgress);
 clockMs+=OTA_RECOVERY_DELAY_MS-1;otaServiceAfterClient();assert(!restarts);
 ++clockMs;otaServiceAfterClient();assert(restarts==1&&!otaRecoveryPending);
 Update.endOk=true;event(UPLOAD_FILE_START);event(UPLOAD_FILE_WRITE,8);event(UPLOAD_FILE_END,0,8);httpOtaFinish();
 assert(server.status==200&&otaSuccess&&Update.ends==2&&restarts==2);
 httpOtaFinish();assert(server.status==400&&restarts==2); // no previous success replay
}
'''
with tempfile.TemporaryDirectory() as t:
    src=Path(t)/"test.cpp";src.write_text(code)
    binary=Path(t)/"test"
    subprocess.run(["c++","-std=c++17",str(src),"-o",str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print("PASS: maintenance hold, teardown failures, durable retry, OTA begin/write/end/abort/abandoned/multi-file, safe recovery and stale-success rejection")
