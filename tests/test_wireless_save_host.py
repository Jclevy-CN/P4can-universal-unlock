"""Exercise the shipped Wi-Fi and Bluetooth setters with fault-injected NVS."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
web = (root / 'web_api.h').read_text()
ble = (root / 's3xy_ble.h').read_text()
assert 'strtol(server.arg(' not in web
code = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <map>
#include <vector>
struct String:std::string{
 using std::string::string;
 String(const std::string &s):std::string(s){}
 String(unsigned char n):std::string(std::to_string(n)){}
 void concat(const char *s,size_t n){append(s,n);}
};
std::map<std::string,std::vector<uint8_t>> values;
bool writable=true,readable=true,available=true;
std::string failReadKey,failWriteKey;
struct Preferences {
 std::string ns;
 bool begin(const char *n,bool){ns=n;return available;}
 void end(){}
 bool isKey(const char*k){return values.count(ns+k);}
 size_t getBytesLength(const char*k){return isKey(k)?values[ns+k].size():0;}
 size_t getBytes(const char*k,void*out,size_t n){
   if(!readable||ns+k==failReadKey||n<getBytesLength(k)||!isKey(k))return 0;
   auto &v=values[ns+k];memcpy(out,v.data(),v.size());return v.size();
 }
 size_t putBytes(const char*k,const uint8_t*d,size_t n){
   if(!writable||ns+k==failWriteKey)return 0;
   values[ns+k]={d,d+n};return n;
 }
 size_t putBool(const char*k,bool b){uint8_t x=b;return putBytes(k,&x,1);}
 bool getBool(const char*k,bool fallback){uint8_t b;return getBytes(k,&b,1)?b:fallback;}
 size_t putUChar(const char*k,uint8_t b){return putBytes(k,&b,1);}
 size_t putString(const char*k,const String& s){return putBytes(k,reinterpret_cast<const uint8_t*>(s.data()),s.size());}
 String getString(const char*k,const char*d){if(!isKey(k))return d;const auto&v=values[ns+k];return String(std::string(v.begin(),v.end()));}
};
#include "config_transaction.h"
#define P4_CAN_DIAG_NVS_WRITE(source,expr) (expr)
void wifiApBuildDefaultSsid(String &s){s="default";}
String wifiApActiveSsid,wifiApActivePassword,acceptedSsid;
std::vector<std::string> apAttempts;
constexpr int P4_NET_AP_FAILED=1;
int p4NetworkPhase=P4_NET_AP_FAILED;
bool p4NetworkBeginWifi(){return true;}
bool p4NetworkStartAp(const char*ssid,const char*password){apAttempts.emplace_back(password);return acceptedSsid==ssid;}
#define P4CAN_SERIAL_PRINTF(...)
#define pdMS_TO_TICKS(x) (x)
void vTaskDelay(int){}
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
#define s3xyLogPush(...)
constexpr int S3XY_MAX_DEVICES=1;
bool s3xyBluetoothEnabled=true,s3xyAutoEnabled=false;
uint32_t millis(){return 100;}
using SemaphoreHandle_t=int*;constexpr int pdTRUE=1,portMAX_DELAY=-1;
int mutex=0;
int xSemaphoreTake(SemaphoreHandle_t m,int){assert(!*m);*m=1;return pdTRUE;}
void xSemaphoreGive(SemaphoreHandle_t m){assert(*m);*m=0;}
struct Device {bool used=true,autoConnect=false,manualPaused=false,connected=false;uint32_t nextAttemptMs=0;char address[24]="addr",name[28]="original";uint8_t singleAction=1,doubleAction=2,longAction=3;};
Device s3xyDevices[1];
struct Server {int status=0;void send(int s,const char*,const char*){status=s;}} server;
bool httpS3xyRequireBluetooth(){return true;}
'''
code += web[web.index('static bool wifiApTextHasControl'):web.index('// Called from setup before the web/BLE/USB writer tasks')]
code += ble[ble.index('static SemaphoreHandle_t s3xyRegistryWriteMutex'):ble.index('static void s3xyRegistrySaveSlot')]
code += ble[ble.index('static bool s3xyRegistryRename'):ble.index('// Called by the schema finalizer')]
code += ble[ble.index('static bool s3xyAutoSetEnabled'):ble.index('static bool s3xyBluetoothMasterPersist')]
for name in ('httpS3xyAutoEnable', 'httpS3xyAutoDisable'):
    start = web.index('static void '+name+'() {')
    code += web[start:web.index('\n}',start)+2]+'\n'
code += r'''
int main(){
 String name,pass;
 s3xyRegistryWriteMutex=&mutex;
 assert(wifiApLoadConfig(name,pass)&&name=="default"&&pass=="12345678");
 values["wifiapssid"]={'o','l','d'};
 assert(!wifiApLoadConfig(name,pass));
 values["wifiappass"]={'l','e','g','a','c','y','P','a','s','s'};
 assert(wifiApLoadConfig(name,pass)&&name=="old"&&pass=="legacyPass");
 String fullName(32,'n'),fullPass(63,'p');
 assert(wifiApPersistConfig(fullName,fullPass));
 writable=false;
 assert(!wifiApPersistConfig("changed","changed-password"));
 assert(wifiApLoadConfig(name,pass)&&name==fullName&&pass==fullPass);
 httpS3xyAutoEnable();assert(server.status==500&&!s3xyAutoEnabled);
 assert(!s3xyRegistrySetAutoConnect(0,true)&&!s3xyDevices[0].autoConnect);
 assert(!s3xyRegistryRename(0,"renamed")&&!strcmp(s3xyDevices[0].name,"original"));
 assert(!s3xyRegistrySetAction(0,"single",9)&&s3xyDevices[0].singleAction==1);
 writable=true;readable=false;
 assert(!wifiApPersistConfig("new","new-password"));
 assert(!wifiApLoadConfig(name,pass));
 // A scalar put that acknowledges its commit is successful, even if a
 // later read would fail. Runtime and persisted flags remain consistent.
 httpS3xyAutoEnable();assert(server.status==200&&s3xyAutoEnabled);
 readable=true;
 assert(wifiApLoadConfig(name,pass)&&name==fullName&&pass==fullPass);
 failReadKey="wifiapapA"; // generation 3 is staged in slot A
 assert(!wifiApPersistConfig("new","new-password"));failReadKey="";
 assert(wifiApLoadConfig(name,pass)&&name==fullName&&pass==fullPass);
 failWriteKey="wifiapapCommit";
 assert(!wifiApPersistConfig("new","new-password"));failWriteKey="";
 assert(wifiApLoadConfig(name,pass)&&name==fullName&&pass==fullPass);
 assert(wifiApPersistConfig("new","new-password"));
 assert(wifiApLoadConfig(name,pass)&&name=="new"&&pass=="new-password");
 acceptedSsid=fullName;assert(wifiApActivate("new","new-password",true)&&wifiApActiveSsid==fullName);
 assert(wifiApLoadConfig(name,pass)&&name=="new"&&pass=="new-password"); // activation does not rewrite settings
 acceptedSsid="";apAttempts.clear();assert(!wifiApActivate("new","new-password",true));
 for(const auto &attempt:apAttempts)assert(attempt!="12345678");
 values["wifiapapA"][5]^=1;
 bool recovered=false;
 assert(wifiApLoadConfig(name,pass,&recovered)&&recovered&&name==fullName&&pass==fullPass); // preceding committed slot
 failReadKey="wifiapapA";
 assert(!wifiApPersistConfig("repair","repair-password"));failReadKey="";
 assert(wifiApLoadConfig(name,pass)&&name==fullName&&pass==fullPass); // only valid slot untouched
 assert(wifiApPersistConfig("repair","repair-password"));
 assert(wifiApLoadConfig(name,pass,&recovered)&&!recovered&&name=="repair");
 values["wifiapapA"][5]^=1;values["wifiapapB"][5]^=1;
 assert(!wifiApLoadConfig(name,pass)&&pass.empty()); // no factory credential on corruption
 assert(s3xyRegistryRename(0,"renamed")&&!strcmp(s3xyDevices[0].name,"renamed"));
 assert(s3xyRegistrySetAction(0,"double",9)&&s3xyDevices[0].doubleAction==9&&s3xyDevices[0].singleAction==1);
 assert(!s3xyRegistrySetAction(0,"invalid",9));
 assert(values["s3xyregd0"][0]==9&&values["s3xyregn0"].size()==7);
 assert(s3xyRegistrySetAutoConnect(0,true)&&s3xyDevices[0].autoConnect);
 available=false;httpS3xyAutoDisable();assert(server.status==500&&s3xyAutoEnabled);
 available=true;httpS3xyAutoDisable();assert(server.status==200&&!s3xyAutoEnabled);
}
'''
with tempfile.TemporaryDirectory() as folder:
    source = Path(folder)/'test.cpp'
    source.write_text(code)
    binary = Path(folder)/'wireless'
    subprocess.run([os.getenv('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',
                    '-I',str(root),str(source),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS Wi-Fi atomic record and S3XY persistence failures')
