"""Exercise the production DMS delay, settings publication and final overlay."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'vehicle_logic.h').read_text(encoding='utf-8')
runtime = (ROOT / 'can_runtime.h').read_text(encoding='utf-8')

def function(signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]

# The actual RX path observes even an AP exit/re-entry between final TX checks.
rx = function('static void handle921(')
observe = rx.index('(void)driverMonitoringObserveAp(true, ap);')
assert rx.index('dasAutopilotStateValid = true;') < observe < rx.index('portEXIT_CRITICAL(&stateMux);')
recovery = runtime[runtime.index('  if (inv.invalidateDas) {'):]
assert recovery.index('(void)driverMonitoringObserveAp(false, false);') < recovery.index('\n  }')

fixture = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "r79_dms_composition_pure.h"
#include "tesla_can_fields_pure.h"
int stateMux=1,driverMonitoringControlMux=2,canTxBarrierMutex=3;
constexpr int portMAX_DELAY=-1,pdTRUE=1;
int depth=0,stack[4]={};bool barrier=false;
void portENTER_CRITICAL(int *m){
  if(*m==stateMux)assert(depth==0);
  if(*m==driverMonitoringControlMux)assert(depth==0||stack[depth-1]==stateMux);
  stack[depth++]=*m;
}
void portEXIT_CRITICAL(int *m){assert(depth>0&&stack[--depth]==*m);}
int xSemaphoreTake(int,int){assert(!barrier);barrier=true;return pdTRUE;}
void xSemaphoreGive(int){assert(barrier);barrier=false;}
uint32_t now=0;uint32_t millis(){return now;}
bool driverMonitoringDisableEnabled=false,profileSupported=true;
bool gateAPActive=false,dasAutopilotStateValid=false,persistOk=true;
bool activeProfileDmsNagSupported(){return profileSupported;}
bool featureBoolPersist(const char*,bool){assert(!barrier&&depth==0);return persistOk;}
static DriverMonitoringDisableDelayPure driverMonitoringDisableDelay = {};
''' + function('static bool driverMonitoringObserveAp(') + '\n' + function('static bool r79DmsControlActive() {') + '\n' + function('static bool driverMonitoringControlApply(') + r'''
void ap(uint8_t state,bool valid=true){
  portENTER_CRITICAL(&stateMux);
  dasAutopilotStateValid=valid;
  gateAPActive=valid&&teslaApStateActivePure(state);
  driverMonitoringObserveAp(valid,gateAPActive);
  portEXIT_CRITICAL(&stateMux);
}
bool overlay(){
  uint8_t d[8]={1,2,3,4,5,0xff,7,8};
  const bool changed=r79DmsApplyFinalOverlayPure(d,r79DmsControlActive());
  assert(d[0]==1&&d[4]==5&&d[6]==7&&d[7]==8);
  assert(d[5]==(changed?0xf7:0xff));
  return changed;
}
int main(){
  now=100;ap(3);assert(!overlay()&&!driverMonitoringDisableDelay.tracking);
  assert(driverMonitoringControlApply(true));
  now=1000;ap(3);assert(!overlay());
  now=4000;ap(4);now=7000;ap(5);now=10000;ap(6);
  now=10999;assert(!overlay());now=11000;assert(overlay());
  // AP exit and re-entry are observed even without a TX or status poll in between.
  now=12000;ap(2);now=12001;ap(3);
  now=22000;assert(!overlay());now=22001;assert(overlay());
  // Invalid AP evidence cancels immediately and requires another full interval.
  now=23000;ap(3,false);assert(!overlay());
  now=23001;ap(3);now=33000;assert(!overlay());now=33001;assert(overlay());
  // Rapid OFF/ON cannot borrow elapsed time. Re-saving ON preserves the interval.
  now=34000;assert(driverMonitoringControlApply(false));assert(driverMonitoringControlApply(true));
  assert(!overlay());now=39000;assert(driverMonitoringControlApply(true));
  now=43999;assert(!overlay());now=44000;assert(overlay());
  // Failed persistence does not mutate the live switch or its qualification.
  persistOk=false;assert(!driverMonitoringControlApply(false));assert(overlay());persistOk=true;
  profileSupported=false;assert(!overlay());profileSupported=true;assert(!overlay());
  now+=9999;assert(!overlay());now++;assert(overlay());
  // millis==0 is a valid start; wraparound does not shorten the ten-second wait.
  driverMonitoringDisableDelay={};now=0;assert(!overlay());
  now=9999;assert(!overlay());now=10000;assert(overlay());
  driverMonitoringDisableDelay={};now=0xfffffff0u;assert(!overlay());
  now=uint32_t(0xfffffff0u+9999u);assert(!overlay());
  now=uint32_t(0xfffffff0u+10000u);assert(overlay());
  // Once qualified, a long latched session is not undone by clock wrap.
  now=0xfffffff0u;assert(overlay());
  assert(depth==0&&!barrier);
  puts("PASS DMS continuous 10s qualification, AP transitions, settings, invalidation and rollover");
}
'''
with tempfile.TemporaryDirectory() as td:
    src = Path(td) / 'dms-delay.cpp'
    exe = Path(td) / ('dms-delay.exe' if os.name == 'nt' else 'dms-delay')
    src.write_text(fixture, encoding='utf-8')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', '-Wall', '-Wextra',
                    '-Werror', '-I' + str(ROOT), str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
