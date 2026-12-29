# Fault injection against the production recovery helpers, no device access.
import os, subprocess, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[1]
web = (root / 'diagnostics/maintenance.h').read_text(encoding='utf8')
ble = (root / 's3xy_ble.h').read_text(encoding='utf8')
source = r'''
#include <map>
#include <string>
#include <cstring>
#include <cstdio>
#include <cassert>
std::map<std::string,int> db;
std::string failRemove;
bool failRead=false,failClear=false,failVerify=false;
struct Preferences{
 std::string prefix;
 bool begin(const char *n,bool){prefix=n;return true;}
 void end(){}
 bool ok(){return !failRead;}
 bool isKey(const char*k){return db.count(prefix+k);}
 bool remove(const char*k){return failRemove!=k&&db.erase(prefix+k);}
 int putBool(const char*k,bool b){db[prefix+k]=b;return 1;}
 bool getBool(const char*k,bool fallback){return isKey(k)?db[prefix+k]:fallback;}
};
using CheckedPreferences=Preferences;
int clears=0;
bool resetFirmwareSettingsPreserveProfileAndBle(){++clears;return !failClear;}
int featureConfigV37DefaultsPure(){return 1;}
bool featureConfigWriteSchema3Values(int){return true;}
bool featureConfigSchema3ReadBackMatches(int){return !failVerify;}
'''
source += web[web.index('static bool settingsResetMark('):web.index('static const char *maintenanceFailure=')]
source += ble[ble.index('static bool registryEraseKeys('):ble.index('static bool bleEraseFailed=')]
source += r'''
int main(){
 assert(settingsResetRecover()&&clears==0);
 assert(settingsResetMark(true));
 failClear=true;assert(!settingsResetFinish()&&db["p4settingspending"]);
 failClear=false;failVerify=true;assert(!settingsResetRecover()&&db["p4settingspending"]);
 failRead=true;assert(!settingsResetRecover()&&clears==2);
 failRead=failVerify=false;assert(settingsResetRecover()&&!db["p4settingspending"]);
 assert(settingsResetRecover()&&clears==3);
 db["s3xyregd1"]=db["s3xyrega1"]=db["s3xyrega2"]=db["s3xyaddr"]=1;
 failRemove="d1";assert(!eraseSavedSlot(1)&&db.count("s3xyrega1"));
 failRemove="";failRead=true;assert(!eraseSavedSlot(1));
 failRead=false;assert(eraseSavedSlot(1)&&eraseSavedSlot(1));
 assert(!db.count("s3xyaddr")&&!db.count("s3xyrega1")&&db.count("s3xyrega2"));
}
'''
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp)/'test.cpp'
    out = Path(tmp)/'test'
    src.write_text(source,encoding='utf8')
    subprocess.run([os.getenv('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(src),'-o',str(out)],check=True)
    subprocess.run([str(out)],check=True)
print('PASS settings reset recovery and BLE registry deletion')
