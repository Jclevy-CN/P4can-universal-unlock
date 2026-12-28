# SmartShift automatic shifting

Replaces the previous UI_enableSmartShift / BODY 0x334 field override.
Pedal Response and AP Accel / Regen retain their original 0x334 processing.

Source: https://github.com/kl79613/P4Can-automatic-shifting
Commit: c61c90dd40153b62271e524bcd354a75900e9749 (MIT, LICENSE retained).
The portable core, runtime adapters and local regression tests are in
`automatic_shift/`.

The five pure headers match [Prerealease f7fdb74](https://github.com/06066060606060/P4can-universal-unlock/tree/f7fdb74800cd13c2bec50c92ab95668939f71cfa/automatic_shift).
Production calls the upstream engine through `gear_shift_lite.h`. Lite keeps
its physical speed routing, settings and manual priority. Every P-origin
repeat requires fresh inputs, a valid template and brake evidence. A continuously valid pedal press can wait for a fresh lamp
transition without a separate pedal-to-lamp deadline. Signal age is measured
from each observation. Only contradictory left/right reports start a separate
300 ms conflict timer. Stale inputs, loss of brake authorization or unresolved
conflict cancel the wait. Run `python3 tests/compare_smartshift_runtime.py`
with the pinned upstream Git object available for the offline V12 comparison.
This uses 40 ms samples and a mock transport. The door-open and pedal-release
cases intentionally stop pending requests earlier than the reference.

The service observes the three physical buses and runs on its own 10ms task.
V12 evaluates radar distances; V13/V14 uses the 0x255 + 0x12B candidate pair.
Optional independent confirmations cover D/R manual steering, Park steering and
D/R obstacle steering. Park steering sign calibration is restricted to Model Y
Legacy; choosing V12 does not implicitly calibrate another model.

On Juniper, AUTO accepts only V13/V14 vehicle advice for automatic direction
selection. A missing pair cannot fall back to V12 distances. A V12 template
alone or an ambiguous pair of templates blocks AUTO execution. Explicit V12
is unavailable on this profile. The status exposes the saved `protocol`,
`profileProtocol` and `protocolSupported`.

Requests copy fresh, validated BODY templates: V12 0x229 or V13/V14 0x678.
Preserve source brake, speed, accelerator, doors, seatbelt, template sample count,
cooldown and final confirmation gates. The default limit is one shift per press, including its confirmation burst. Disable/re-enable and CAN recovery retain the consumed brake epoch.
The final application TX mutex serializes execution with recovery/configuration.
Observers/templates and candidate trackers are invalidated on recovery. Passive
mode, administrative hold, unavailable controllers and unsupported BODY-A /
CHASSIS-B routing block execution. Model YL is unsupported by this port.

Settings > SmartShift exposes execution, protocol, speed bus, seatbelt and three
independent steering switches, plus the Unlock-more controls: brake-confirmation
bypass, shifts-per-brake-cycle, steering-wheel D/R/P mappings, retained wheel
brake authorization, right-wheel press-to-P, and Park radar thresholds. Status
includes candidate/source, deny reason, template readiness, request/
confirmation/failure counts, wheel state and front/rear radar rule. It is
independent of LAB.

GET /api/smartshift/stats
POST /api/smartshift/update with one or more fields:
enabled, protocol (AUTO/V12/V13V14), speedBus (physical port: 1 CHASSIS for standard profiles, 2 PARTY for YL;
unsupported selections are rejected; status exposes expectedSpeedBus and speedBusSupported),
requireSeatbelt, requireSteering, steeringFallback, parkSteeringFallback,
brakeBypass, shiftLimit (0 = unlimited), scrollEnabled, scrollBrakeAuth,
scrollLP/scrollLN/scrollRP/scrollRN (0 none, 1 D, 2 R, 3 P, 4 D/R toggle),
pressParkMode (0 off, 1 single click, 2 hold),
maxKph (0..8), hardCutKph (1..30, >= maxKph), cooldownMs (0..10000),
pDeg/drDeg/obstacleDeg (1..720), obstacleCm (1..499),
parkSideThresholdCm (10..200, default 30), parkRearDeltaCm (50..450, default 180).

Wheel inputs are read from 0x3C2 MUX1. Right-wheel press-to-P is limited to a
zero-speed dwell and is rate-limited. Park requests can synchronize with the
physical brake lamp (BODY 0x3E2/0x3E3) and use a bounded 20 ms confirmation
burst while the request is pending. The source `gearshift/cfg_v1` namespace is
accepted once for migration; future saves use `features/autoShiftCfg`.

The two Park thresholds apply to the distance hint in `parkScans` on the status
endpoint. It reports the filtered front and rear measurements and the distance
rule. On Juniper, `parkSteeringHint` displays the source's D/R interpretation
of a fresh Park steering sample when Park steering is selected. Both hints are
diagnostic. The journal includes the observed brake lamp independently of brake
authorization.

Configuration is stored in features/autoShiftCfg with readback verification.
New normal saves use the Unlock-more-compatible 32-byte v5 record. The loader
accepts older 16, 18, 20, 22, 26 and 28-byte records and applies safe defaults
for the added controls. When an old 28-byte v4 record contains opaque extension
bytes, an edited save uses the target-only 35-byte v6 wrapper so those bytes are
retained. Existing reset operations already clear features. The old
features/smartshift word is ignored and cannot enable actual gear execution. A
new installation defaults execution OFF.

Validation: tests/test_automatic_shift_host.py compiles the three upstream core
suites and actual adapted runtime/web under ASan/UBSan, including an observed
V12 brake-triggered request and maintenance/recovery/configuration interlocks.
The standalone demo simulates configuration and status; it does not change gears.

Upstream reports testing primarily on a 2021 radar-equipped Model Y (V12).
Host and firmware builds do not validate physical vehicle behavior.
Model 3 and Juniper execution remain unverified; host results do not prove ECU
acceptance or correct vehicle movement.

### Lite.4 safety restrictions
YL active SmartShift is unavailable until the complete physical signal map is
independently verified. Legacy brake-bypass configuration is not supported for
active requests. All active requests require valid physical brake evidence;
an uncertain request is never replayed. Existing diagnostic fields are retained
for compatibility, not permission to bypass the gate.

### Lite.4.1 持久化启用状态
有效且与车型、协议、物理车速来源兼容的当前版本 NVS 记录
可以恢复用户保存的启用状态。首次安装、读取失败、配置损坏、不兼容车型
或依赖已停用制动绕过的旧配置保持关闭。恢复的仅是用户许可，不是历史
动作、观测、模板或制动周期；所有既有实时门控不变。
