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
struct Preferences {
 std::string ns;
 bool begin(const char *n,bool){ns=n;return available;}
 void end(){}
 bool isKey(const char*k){return values.count(ns+k);}
 size_t getBytesLength(const char*k){return isKey(k)?values[ns+k].size():0;}
 size_t getBytes(const char*k,void*out,size_t n){
   if(!readable||n<getBytesLength(k)||!isKey(k))return 0;
   auto &v=values[ns+k];memcpy(out,v.data(),v.size());return v.size();
 }
 size_t putBytes(const char*k,const uint8_t*d,size_t n){
   if(!writable)return 0;
   values[ns+k]={d,d+n};return n;
 }
 size_t putBool(const char*k,bool b){uint8_t x=b;return putBytes(k,&x,1);}
 bool getBool(const char*k,bool fallback){uint8_t b;return getBytes(k,&b,1)?b:fallback;}
 String getString(const char*k,const char*){return !strcmp(k,"ssid")?"old":"legacyPass";}
};
#include "config_transaction.h"
#define P4_CAN_DIAG_NVS_WRITE(source,expr) (expr)
void wifiApBuildDefaultSsid(String &s){s="default";}
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
#define s3xyLogPush(...)
constexpr int S3XY_MAX_DEVICES=1;
bool s3xyBluetoothEnabled=true,s3xyAutoEnabled=false;
uint32_t millis(){return 100;}
struct Device {bool used=true,autoConnect=false,manualPaused=false,connected=false;uint32_t nextAttemptMs=0;};
Device s3xyDevices[1];
struct Server {int status=0;void send(int s,const char*,const char*){status=s;}} server;
bool httpS3xyRequireBluetooth(){return true;}
'''
code += web[web.index('static bool wifiApTextHasControl'):web.index('static bool wifiApStartOnce')]
code += ble[ble.index('static bool s3xyPersistAuto'):ble.index('// Called by the schema finalizer')]
code += ble[ble.index('static bool s3xyAutoSetEnabled'):ble.index('static bool s3xyBluetoothMasterPersist')]
for name in ('httpS3xyAutoEnable', 'httpS3xyAutoDisable'):
    start = web.index('static void '+name+'() {')
    code += web[start:web.index('\n}',start)+2]+'\n'
code += r'''
int main(){
 String name,pass;
 wifiApLoadConfig(name,pass);assert(name=="old"&&pass=="legacyPass");
 String fullName(32,'n'),fullPass(63,'p');
 assert(wifiApPersistConfig(fullName,fullPass));
 writable=false;
 assert(!wifiApPersistConfig("changed","changed-password"));
 wifiApLoadConfig(name,pass);assert(name==fullName&&pass==fullPass);
 httpS3xyAutoEnable();assert(server.status==500&&!s3xyAutoEnabled);
 assert(!s3xyRegistrySetAutoConnect(0,true)&&!s3xyDevices[0].autoConnect);
 writable=true;readable=false;
 assert(!wifiApPersistConfig("new","new-password"));
 httpS3xyAutoEnable();assert(server.status==500&&!s3xyAutoEnabled);
 readable=true;
 wifiApLoadConfig(name,pass);assert(name=="new"&&pass=="new-password");
 values["wifiapapV1"][5]^=1;
 wifiApLoadConfig(name,pass);assert(name=="default"&&pass!="legacyPass");
 httpS3xyAutoEnable();assert(server.status==200&&s3xyAutoEnabled);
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
