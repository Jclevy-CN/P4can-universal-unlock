"""Offline-only SmartShift service comparison. Requires the pinned Git object.

Uses the existing in-memory CAN stub. No device, socket or frame export.
Run with python3 tests/compare_smartshift_runtime.py from the repository.
"""
import json
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = json.loads((ROOT / "automatic_shift/UPSTREAM.json").read_text())["integration_base"]
CASES = ("idle", "confirm", "wait", "hold", "late_lamp", "door_open",
         "pedal_release", "passive", "tx_error")
# Both runtimes see the same simulated time. The older RX signature
# gets time from the stub clock, not the extra captured-time arguments.
COMPAT = """
static void gearHintDisplayObserveRaw(uint8_t bus,uint32_t id,uint8_t len,
    bool ext,bool remote,const uint8_t *data,uint32_t,uint32_t ms) {
  assert(ms==millis());
  gearHintDisplayObserveRaw(bus,id,len,ext,remote,data);
}
"""
MAIN = r"""
int main(int argc,char **argv) {
  assert(argc==2);
  const std::string scenario=argv[1];
  gearshift::Config cfg;
  cfg.protocol=gearshift::Protocol::V12;
  cfg.speedBus=1;
  cfg.enabled=true;
  assert(gearshift::configValid(cfg));
  gearShiftConfig=cfg; // Compare runtime only, independent of NVS schema.
  AutoFixture f;
  f.lampSeen=true;
  f.lamp=scenario=="hold";
  f.brake=0x2f;
  for(int i=0;i<35;++i) tick(f);
  assert(sent==0);
  if(scenario=="idle"){ assert(sent==0); return 0; }
  passive=scenario=="passive";
  if(scenario=="tx_error") sendResult=-1;
  f.brake=0xcf;
  for(int i=0;i<45;++i){
    if(i==(scenario=="late_lamp"?10:1)) f.lamp=true;
    if(i==2 && scenario=="door_open") f.left=0x21;
    if(i==2 && scenario=="pedal_release") f.brake=0x2f;
    if(i==3 && scenario=="confirm") f.gear=4;
    tick(f);
    const auto &state=gearShiftEngine.state;
    printf("%d %d %u %u %u\n",i,sent,unsigned(state.state),
           unsigned(state.confirmations),unsigned(state.failures));
  }
}
"""


def compare():
    fixture = (ROOT / "tests/test_automatic_shift_adapter.cpp").read_text()
    prefix, marker, _ = fixture.partition("int main(){")
    if not marker or "int p4CanSendFrame(" not in prefix:
        raise RuntimeError("Host fixture changed. Verify stub before running.")
    prefix = prefix.replace('#include "automatic_shift/gear_shift_web.h"', '')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        upstream = work / "reference"
        (upstream / "automatic_shift").mkdir(parents=True)
        paths = ["das_status_pure.h", "isa_suppression_pure.h", "tesla_can_fields_pure.h",
                 "vehicle_profile.h", "ulc_compositor_pure.h", "tsl9_hands_on_0x399_pure.h"]
        paths += ["automatic_shift/" + name for name in BASE["unmodified_files"] +
                  ["gear_shift_runtime.h", "gear_hint_display_runtime.h", "gear_shift_diag.h"]]
        for path in paths:
            data = subprocess.check_output(["git", "show", BASE["commit"] + ":" + path], cwd=ROOT)
            (upstream / path).write_bytes(data)
        traces = {}
        for name, include in (("upstream", upstream), ("lite", ROOT)):
            src = work / (name + ".cpp")
            exe = work / name
            source = prefix
            if name == "upstream":
                source = source.replace("using namespace gearhintv12live;", COMPAT + "using namespace gearhintv12live;")
            src.write_text(source + MAIN)
            subprocess.run(["g++", "-std=c++17", "-fsanitize=address,undefined",
                            "-I", str(include), str(src), "-o", str(exe)], check=True)
            traces[name] = {case: subprocess.check_output([str(exe), case], text=True).splitlines()
                            for case in CASES}
        print("case             upstream/lite mock calls    first different tick")
        # Compare state, mock calls and outcomes at every 40 ms sample.
        differences = {"door_open": 2, "pedal_release": 2}
        for case in CASES:
            a, b = (traces[name][case] for name in ("upstream", "lite"))
            assert len(a) == len(b)
            first = next((i for i, pair in enumerate(zip(a,b)) if pair[0]!=pair[1]), None)
            counts = [int(t[-1].split()[1]) if t else 0 for t in (a,b)]
            print(f"{case:16} {counts[0]:3}/{counts[1]:3}                     {first if first is not None else 'same'}")
            assert first == differences.get(case), case
            if case in differences:
                assert counts[0] > counts[1], case
                assert counts[1] == 1, case
            if case in ("confirm", "wait", "hold", "late_lamp"):
                assert counts[0] > 0
            if case in ("idle", "passive"):
                assert counts == [0,0]


if __name__ == "__main__":
    compare()
