"""Offline checks for the Lite build. Does not send frames or contact a vehicle."""
from pathlib import Path
import gzip
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
def read(name):
    return (ROOT / name).read_text(encoding='utf-8')

ino = next(ROOT.glob('*.ino')).read_text()
web = read('web_api.h')
rx = read('can_runtime.h')
html = read('zh-CN/dashboard_source.zh-CN.html')
header = read('index_html.h')
assert gzip.decompress(bytes.fromhex(''.join(re.findall(r'0x([0-9A-F]{2})',header)))) == html.encode()
assert 'index_html_zh.h' not in header
assert 'fsd-lite' in ino
assert not re.search(r'\b(?:seatControlTask|sruTask|eapNrLoad|sruLoad|dcasLoad|r79CfgLoad|summonCfgLoad|seatLoad|hcEchoLoad)\b',ino)
assert not re.search(r'\b(?:injectTLSSC|r79ProcessStockFrame|r79FixedTick|r79TransportSliceTick|injectDriverAssistControl|eapNrObserve331|hcEchoObserve|dcasObserve|seatObserve|blinkATxTick|sruHandlePhone|chinaRestoreEcho|injectUlcSnooze3fdMux1)\(',rx)
assert 'gearShiftObserveStalk(' in rx and 'gearStalkYieldActive()' in read('automatic_shift/gear_shift_runtime.h')
assert 'loaded.enabled = false;' in read('automatic_shift/gear_shift_runtime.h')
assert 'labMenuEnabled = true;' in ino and 'researchCaptureInit();' in ino
routes = set(re.findall(r'server\.on\("(/[^"]*)"',web))
for route in routes:
    assert not re.match(r'/api/(seat|blinkA|dcas|max-offset|country|ulc|lab|r79|summon|features/(door-cancel|ap-drive-profile)|service-mode/(restore|anti-restart))',route),route
for endpoint in ('nag/config','driver-monitoring/config','isa-suppression/config','pedalmap/set',
                 'door-hazard/stats','door-hazard/update','lighting/stats','lighting/update','smartshift/update','preheat/stats','preheat/set','service-mode/enter',
                 'snapshot','s3xy/device/action','researchcapture/start','researchcapture/log.csv',
                 'system/stats','ota/status'):
    assert '/api/'+endpoint in routes,endpoint
assert '/update' in routes
panels=set(re.findall('data-panel="(panel[^"]+)"',html))
assert {'panelDoorHazard','panelLighting'} <= panels
assert rx.count('doorHazardObserve(')==3 and rx.count('doorHazardTick(')==1
assert 'doorHazardConfigLoad();' in ino and 'lightingSettingsLoad();' in ino
assert '"dhz"' not in read('door_hazard.h') and '"ambBlink"' not in read('lighting/lighting_runtime.h')
assert not panels.intersection({'panelR79','panelDcas','panelBlink','panelUlc','panelSeat','panelTlssc','panelSummonRange'})
for panel in panels:
    assert f'id="{panel}"' in html,panel
for script in re.findall(r'<script[^>]*>(.*?)</script>',html,re.S):
    subprocess.run(['node','--check'],input=script,text=True,check=True)
# Exercise the actual manual override and NVS lighting decoder with no CAN driver.
def function(source,signature):
    start=source.index(signature)
    return source[start:source.index('\n}',start)+2]
shift=read('automatic_shift/gear_shift_runtime.h')
lamp=read('lighting/lighting_runtime.h')
snippet='''
#include <cassert>
#include <cstdint>
uint32_t now=0, gearStalkActionMs=0, rawConfig=0;
uint32_t millis(){return now;}
#include <cstring>
bool lite=false, lightingHighStrobePermission=false, lightingRearFogPermission=false;
bool lightingPermission=false;
uint8_t lightingBrakeMode=0;
struct Preferences {
  bool begin(const char*,bool){return true;}
  uint32_t getUInt(const char* key,uint32_t fallback){return lite || !strcmp(key,"lighting") ? rawConfig : fallback;}
  void end(){}
};
'''
snippet+=re.search(r'static constexpr uint32_t kGearStalkYieldMs[^;]+;',shift)[0]+'\n'
snippet+=function(shift,'static inline void gearShiftObserveStalk')+'\n'
snippet+=function(shift,'static inline bool gearStalkYieldActive')+'\n'
snippet+=lamp[lamp.index('static void lightingSettingsLoad()'):lamp.index('  uint32_t secs=0;',lamp.index('static void lightingSettingsLoad()'))]+'}'+'\n'
snippet+='''
int main(){
  uint8_t stalk[3]={0,0,0};
  gearShiftObserveStalk(stalk,10);assert(!gearStalkYieldActive());
  stalk[1]=0x20;gearShiftObserveStalk(stalk,20);
  now=21;assert(gearStalkYieldActive());
  gearShiftObserveStalk(stalk,30);assert(gearStalkActionMs==20);
  now=20+kGearStalkYieldMs;assert(!gearStalkYieldActive());
  stalk[1]=0;stalk[2]=1;gearShiftObserveStalk(stalk,now);assert(gearStalkYieldActive());
  for(int profile=0;profile<2;++profile) for(unsigned v=0;v<32;++v){
    lite=profile;lightingHighStrobePermission=lightingRearFogPermission=false;
    rawConfig=0x100|v;lightingPermission=false;lightingBrakeMode=0;lightingSettingsLoad();
    const auto mode=(v>>1)&3;
    assert(lightingPermission==(mode<=2 && (v&1)));
    assert(lightingHighStrobePermission==(lite && mode<=2 && (v&8)));
    assert(lightingRearFogPermission==(lite && mode<=2 && (v&16)));
    assert(lightingBrakeMode==(mode<=2?mode:0));
  }
}
'''
with tempfile.TemporaryDirectory() as temp:
    exe=Path(temp)/'lite'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-x','c++','-','-o',exe],input=snippet,text=True,check=True)
    subprocess.run([exe],check=True)
print('PASS Lite routes, dispatch, dashboard, manual priority and retained lighting configuration')
