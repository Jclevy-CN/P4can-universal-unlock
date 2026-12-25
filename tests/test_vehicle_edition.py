"""Exercise actual profile persistence, capability and BLE policy using an in-memory NVS."""
import os, re, subprocess, tempfile, gzip
from pathlib import Path

root = Path(__file__).resolve().parents[1]
def read(f):
    return (root/f).read_text()

profile = read('vehicle_profile.h').replace('#include "nvs_checked.h"', '')
ble = read('s3xy_ble.h')
source = r'''
#include <cassert>
#include <map>
#include <string>
#include <cstdint>
#define ARDUINO 1
static std::map<std::string,uint8_t> kv;
static int remaining = -1;
struct Preferences {
  bool begin(const char*,bool){return true;}
  bool ok(){return true;}
  void end(){}
  unsigned putUChar(const char *key,uint8_t n){
    if(remaining==0)return 0;
    if(remaining>0)--remaining;
    kv[key]=n;return 1;
  }
  unsigned putBool(const char *key,bool b){return putUChar(key,b);}
  uint8_t getUChar(const char *key,uint8_t d){return kv.count(key)?kv[key]:d;}
  bool getBool(const char *key,bool d){return getUChar(key,d);}
};
using CheckedPreferences=Preferences;
bool canMaintenanceActive(){return false;}
'''
source += profile.replace('#pragma once','')
source += re.search(r'enum S3xyAction .*?\n};', ble, re.S)[0]+'\n'
source += re.search(r'static bool s3xyActionSupportedForCurrentProfile.*?\n}',ble,re.S)[0]
source += r'''
struct MockServer {
 bool confirm=false,timing=false;
 bool hasArg(const char* key){return strcmp(key,"confirm")==0?confirm:timing;}
} server;
bool denied=false;
void httpEditionDenied(){denied=true;}
'''
source += read('web_api.h').split('static void httpUlcUpdate() {',1)[1].split('FeatureConfigMigrationPure before',1)[0].join(['void checkUlcAccess(){','}'])
source += r'''
bool boot(){
 vehicleEdition=VehicleEdition::Unset;
 vehicleProfileSetupMode=true;
 return vehicleProfileLoadFromNvs();
}
int main(){
 using E=VehicleEdition;
 for(auto s:{"","0","ap","FSD ","EAP2","unknown"})assert(parseEdition(s)==E::Unset);
 assert(!editionAllowsExtras());
 for(uint8_t model=1;model<=5;++model){
   auto topology=vehicleProfileDefaultTopology(model);
   auto turn=vehicleProfileDefaultTurn(model);
   if(model==VEHICLE_MODEL_3_HIGHLAND){
     assert(!vehicleProfileSave(model,topology,turn,E::AP));
     turn=TURN_SIGNAL_STALKLESS;
   }
   for(auto e:{E::AP,E::EAP,E::FSD}){
     assert(parseEdition(editionName(e))==e);
     assert(vehicleProfileSave(model,topology,turn,e));
     assert(boot()&&!vehicleProfileSetupMode&&vehicleEdition==e&&activeVehicleProfile==model);
     bool allow=e!=E::FSD;
     assert(editionAllowsExtras()==allow);
     assert(editionAllowsApOnly()==(e==E::AP));
     assert(activeProfileUlcNoConfirmSupported()==(e==E::AP&&vehicleProfileUlcNoConfirmSupported(model,topology)));
     for(int mask=0;mask<4;mask++){
       denied=false;server.confirm=mask&1;server.timing=mask&2;
       checkUlcAccess();
       assert(denied==(e!=E::AP&&mask!=0));
     }
     for(auto a:{15,16})assert(s3xyActionSupportedForCurrentProfile(a)==
         (e==E::AP&&activeTurnSignalVariant==TURN_SIGNAL_STALK));
     assert(activeProfileAdvancedEapSupported()==(allow&&vehicleProfileAdvancedEapSupported(model,topology)));
     assert(activeProfileEuUnlockSupported()==(allow&&vehicleProfileEuUnlockSupported(model,topology)));
     assert(s3xyActionSupportedForCurrentProfile(S3XY_ACTION_TLSSC_TOGGLE)==allow);
     assert(s3xyActionSupportedForCurrentProfile(S3XY_ACTION_NOA_CANCEL)==allow);
     assert(s3xyActionSupportedForCurrentProfile(S3XY_ACTION_RESEARCH_CAPTURE_A));
     if(!allow)for(auto a:{8,9,15,16})assert(!s3xyActionSupportedForCurrentProfile(a));
   }
 }
 kv.erase("edition");assert(!boot()&&vehicleProfileSetupMode&&!editionAllowsExtras());
 kv["edition"]=99;assert(!boot()&&!editionAllowsExtras());
 for(int fail=0;fail<7;fail++){
   remaining=-1;assert(vehicleProfileSave(2,2,1,E::FSD));
   remaining=fail;assert(!vehicleProfileSave(3,2,1,E::AP));
   assert(!boot()||vehicleEdition==E::FSD);
   assert(!editionAllowsExtras());
 }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary=Path(tmp)/'edition'
    subprocess.run([os.getenv('CXX','g++'),'-std=c++17','-I',str(root),'-x','c++','-','-o',binary],
                   input=source,text=True,check=True)
    subprocess.run([binary],check=True)
web=read('web_api.h')
blocked=[]
for route,handler in re.findall(r'server.on\("(/api/[^"]+)",\s*HTTP_POST,\s*([^;]+)\);',web):
    if route.startswith(('/api/service-mode/','/api/summon/','/api/summon-range/','/api/blinkA/',
                         '/api/r79/','/api/ulc/','/api/lab/auto-lane-change/','/api/lab/summon-heartbeat/',
                         '/api/features/door-cancel','/api/features/ap-drive-profile','/api/driver-monitoring/')):
        policy = 'editionAllowsApOnly' if route.startswith(('/api/service-mode/','/api/lab/auto-lane-change/')) else 'editionAllowsExtras'
        assert policy+'() ?' in handler and ': httpEditionDenied' in handler,route
        blocked.append(route)
assert len(blocked)==25,blocked
sketch=next(root.glob('*.ino')).read_text()
assert 'if (editionAllowsApOnly()) {\n    serviceSettingsLoad();\n    eapNrLoad();' in sketch
assert 'if (editionAllowsApOnly()) autoLaneChangeLabCfgLoadAndMigrate();' in sketch
assert 'if (editionAllowsApOnly()) eapNrPersistFrame();' in web
rx=read('can_runtime.h')
for name,count in [('eapNrTick',1),('eapNrObserve331',3),('chinaRestoreEcho',3),('uiAutoLaneChangeObserveAndInjectCan',2)]:
    locations=[line for line in rx.splitlines() if name in line]
    assert len(locations)==count and all('editionAllowsApOnly()' in line for line in locations),name
for src,h in [('dashboard_source.html','index_html.h'),('zh-CN/dashboard_source.zh-CN.html','index_html_zh.h'),
              ('zh-TW/dashboard_source.zh-TW.html','index_html_tw.h')]:
    assert gzip.decompress(bytes.fromhex(''.join(re.findall('0x([A-F0-9]{2})',read(h)))))==(root/src).read_bytes()
print('PASS 5 models x 3 editions, migration, interrupted writes, BLE, 25 POST guards and 3 dashboards')
