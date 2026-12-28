# Current AP high beam behavior

The sole behavior baseline is Lite 4.10 commit
`0d4e99bf6e20d8464346314b2c68fb0b5496460f`. This section supersedes the
historical AP handoff/course descriptions below. Brake, fog and ambient behavior
remain on the current branch.

Saved permission alone produces no beam output. A genuine PUSH or normalized
steering-wheel button press toggles the same `LightingAp1RunPure` latch with its
500 ms accepted-edge guard. AP loss, permission loss, input timeout, profile
change, recovery and transport hold reset the run. The button adapter requires
a released sample before a press; startup, held inputs and self echoes cannot
create an edge. It has no beam-control state machine.

Both inputs use the same 4.10 BODY 0x3E9 decision composer and lamp-report
selection. There is no OEM latch/bilateral-ON prerequisite, native-dip permanent
relinquishment or fixed session duration. Unrelated bits and AHLB override remain
as received. Cancellation emits no forced OFF decision. Failed enqueue retains
the baseline run and retry quota rather than changing the control policy.

Stalk recovery retains the exact 4.10 four-PUSH train, 10 ms spacing, 300 ms retry
interval, eight-attempt limit and own-echo suppression. A physical stalk replay
requires the stalk profile and a fresh valid 0x249 template. Button-only profiles
do not invent a stalk or button replay waveform: their adapter changes input
only. Shared 0x3E9 behavior does not prove equal physical lamp acceptance.

`tests/fixtures/lighting_4_10` pins the actual source for differential host tests.
Legacy `apCourse*` API keys remain compatible diagnostics; they do not select a
second strategy. Host tests do not establish vehicle acceptance; no target
firmware or on-vehicle validation is claimed.

---

# Lighting Features integration

AP Forced High Beam, High Beam Strobe, Rear Fog Strobe and Dynamic Brake Light are active. The pure reference
header is copied unchanged from the user-supplied Desktop/light directory; hashes
and excluded features are recorded in SOURCE.json. The runtime and HTTP adapter
are new files. The original lighting_features.h runtime is not compiled.

AP Forced High Beam is a saved permission, not a saved running state. A valid
BODY 0x249 outward PUSH while AP is fresh (DAS 3/4/5/6, maximum age 3000 ms)
starts the run; a second PUSH stops it. No PUSH replay is available for a stalkless
profile. The runtime strictly rejects missing AP timestamps, unlike the reference
host-harness exception. No beam bits are written on cancellation or AP exit.

Active runs compose BODY 0x3E9 DAS_highLowBeamDecision = 2 (d1 bits3..4)
while preserving the source DAS_ahlbOverride (d3 bit0). A fresh lamp-dark report on BODY 0x3F5 / 0x3F6
can trigger four BODY 0x249 PUSH frames, at least 10 ms apart. Counters and CRCs
advance per accepted frame. Native driver PUSH and normal blinker work take
priority. The reference limits top-ups to eight trains per dark episode, spaced
300 ms apart, and ignores its own PUSH echoes for 700 ms.

Dynamic Brake Light defaults to Off. A valid applied CHASSIS 0x145 (ESP,
8 bytes) **or** 0x39D (IBST, 3 or 5 bytes) counts even when the other source
reports release. Samples expire after 300 ms. D and speed must be fresh
within 500 ms. The vehicle decides how to render BODY 0x3E9 d2 bit6.

- Light press requires >8 km/h and fresh native lamp evidence from ESP
  or the BODY lamp reports. Conflicting BODY reports cannot confirm the lamp.
- Hard press follows the [ESP32-P4-3Can v1.2.2 hard profile](https://github.com/Jclevy-CN/ESP32-P4-3Can/blob/64c3880d38a65f7ccebf5f839ae69baa0e96a803/features/mod_drive_aux.h#L138).
  At >=35 km/h an applied pedal must coincide with longitudinal acceleration
  <= -4.5 m/s² (0x118) or an applied ESP sample with byte 5 in 68..254.
  This pressure proxy is not independently calibrated. Each qualifying tick
  renews a 1200 ms hold, including after a valid release. Below 8 km/h,
  outside D or without valid drive context or any valid pedal, it cancels.
  This is supplemental test functionality. Physical response is unverified.

On release,
the original received brake bit is restored; the vehicle's own request is preserved.
Hazard and headlight requests in d0 are never changed. Body templates expire
after 1500 ms; stalk templates after 200 ms. Both require valid checksums.

High Beam Strobe is a saved permission: the toggle alone never flashes. On
stalk profiles only, three PULL rising edges within 3000 ms start a RAM-only run;
a fourth pull stops it after the reference's 600 ms cancellation guard. BODY
0x249 alternates PULL/IDLE every 70 ms, refreshing the current level at 20 ms.
Counters/CRC use the existing stalk template. Normal blinker work and real PUSH
commands have priority. AP high-beam writes pause while the strobe owns 0x249.
Turning permission OFF sends the pending IDLE release if a fresh template and
transport are available. Own recent transmitted frames are filtered from gestures.

Rear Fog Strobe is a saved permission, using BODY 0x3C2 MUX1: hold the right
scroll wheel (d1 bits4..5 = 2) while scrolling the left wheel downward (signed
six-bit d2 < 0). A released gesture must be observed first. One gesture starts
20 flashes, 100 ms per half-cycle. Holding it does not retrigger. Only BODY
0x273 d2 bit7 changes; all other bytes come from the latest real DLC8 template,
which expires after 1500 ms. No byte0 marker or guessed checksum is added.
Failed enqueues retain the edge quota and retry at 100 ms, abandoning after
5000 ms of failures. OFF requests a final dark edge when needed.

The supplied runtime drives high beams through SCCM_leftStalk (0x249); it has
no verified steering-wheel headlight-button decoder for stalkless vehicles.
The older 0x3C2 high-beam write is explicitly described as ineffective by its
runtime comments and is not enabled here. The rear-fog scroll-wheel gesture is
separate and available on profiles with or without a stalk; vehicle acceptance
still requires physical validation.

All sends use the final TX barrier and physical BODY bus, respect administrative
hold / passive USB mode / controller availability / recovery epochs / applicable
non-Summon admission, and never mutate a received buffer. Only a successful
enqueue advances TX counters and pending PUSH counts. Settings use the existing
features namespace, key lighting, and are cleared by existing reset operations.
The extra task runs every 5 ms; all three physical RX routes feed the observer.

GET /api/lighting/stats reports settings, AP/run state and enqueue counters.
POST /api/lighting/update accepts apForcedHighBeam=0|1, highBeamStrobe=0|1,
rearFogStrobe=0|1 and/or dynamicBrakeMode=0|1|2.
Malformed values are rejected; unsupported stalk permission requests return 409.
Permissions persist in the existing lighting word (new bits3/4); old saved words
retain their AP/brake settings and default both new permissions OFF. Running
sequences are never restored after reboot, recovery or transport hold.

The screenshot's 0x259 conflicts with the supplied implementation: the actual
DAS_bodyControls frame is 0x3E9. Brake bit assignments/thresholds and lamp behavior
are inherited from the supplied reference, whose comments explicitly mark the
pedal mapping as requiring vehicle verification. Local tests prove code behavior,
not vehicle acceptance or physical lamp operation. No firmware build was run.

Host verification (from the project root, Linux/WSL with g++):

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined -I . tests/test_lighting_runtime.cpp -o /tmp/p4_lighting_test
/tmp/p4_lighting_test
```

## FSD Lite integrated lighting extension

The new ambient effects follow fresh genuine OEM frames; they do not free-run.
Arbitration is OEM/transport hold, blind warning, then turn indication. Restoration
uses the latest genuine template and relinquishes on unavailable transport.
Existing manual lighting and legacy turn effects retain their cadence.

Blind diagnostics decode the openDBC Model 3 PARTY DAS_status definition
(0x39B), track each bus separately, reject malformed/checksum-invalid frames,
and require counter continuity and fresh samples. Values 1 and 2 indicate
warning, 3 unavailable. The actual Model Y HW4 interface mapping and checksum
are not validated on hardware. The candidate ModelY 2026.26.6.5
UI_ambientLightingCtrls layout from [talas9/tesla-can-signal-db](https://github.com/talas9/tesla-can-signal-db/blob/main/docs/modely/2026.26.6.5/veh/ui/ui_ambientlightingctrls.md) supplies six
target bits. The v8 setting `blindScope` selects panels (0), front doors
(1), panels and front doors (2), or panels and both doors (3) on each
warning side. New configurations default to 2 with output disabled and
100%/40% day/night levels. Older records migrate to panels only, retaining
saved brightness. Each zone independently requires a fresh OEM baseline
(1500 ms). Missing zones are skipped. Invalid/disabled
templates and rapid OEM streaming relinquish ownership.

A new genuine OEM frame addressing an owned region supersedes its software
ownership; this does not prove physical restoration. Don't spend a separate
follow window on an already addressed region. For other released regions,
restore their cached individual color/brightness only with a fresh baseline.
Priority is per-region blind > turn. One RGB/brightness group per genuine
OEM frame; if OEM refreshes all regions each time, the highest-priority
warning may delay lower effects. Equal-priority incompatible groups rotate
fairly. Never free-run the scoped engine or replay expired events. DBC
brightness is an absolute 0..100 percentage for scoped output; unknown
day/night uses the lower configured value. Normal firmware retains legacy turn output semantics while no scoped
warning or release is active. During a warning, only the opposite side can show an enabled
turn effect (BODY 0x3E2 left, 0x3E3 right). The warning takes priority even
if a baseline is missing. Release uses per-zone OEM values before legacy
turn output resumes.
No hardware validation of candidate target routing, physical color restoration,
or timing has been performed. The v7 configuration introduces explicit normal-output opt-in.
Diagnostics distinguish warning zones, compatible baseline zones, enqueued
ownership by effect, relinquished and expired regions (not lamp feedback).

Rapid-deceleration diagnostics use the candidate PARTY speed signal (0x257)
and consecutive, time-bounded samples, with plausibility checks, cooldown
and rearm. The speed frame is checked using openDBC Tesla DI_speed additive checksum (byte 0). The Model Y hardware mapping and physical lamp behavior remain unvalidated. The design
includes brake and regenerative deceleration without requiring pedal input.

Both diagnostics are available in normal firmware. Blind ambient output may be
explicitly enabled on a valid configured profile with supported standard BODY
control topology; setup, profile errors and unsupported topology inhibit output.
Automatic fog has an independent default-off opt-in on the configured standard
BODY topology for closed-course testing; do not enable on public roads. Standalone
scoped turn effects require P4_LIGHTING_ISOLATED_BENCH. The flag does
not verify physical isolation. Candidate blind routing remains supplemental and
unvalidated on hardware.
Manual/OEM lighting takes precedence over the simulated automatic fog request.
Manual rear fog retains the original 2–15 second setting, gesture and time backstop. Automatic fog alone uses per-event 1–30 complete cycles (default 5), with a minimum starting speed selectable from 30 to 120 km/h (default 40). The remaining automatic queue saturates at 30 cycles while retaining phase. Distinct deceleration episodes may append at the configured 1–60 s cooldown (default 10 s); an ongoing episode cannot repeatedly append. Automatic has no fixed total duration; a no-progress watchdog and bounded OFF attempt remain. Enqueued edges are not physical lamp feedback.
No road-use compliance or physical lamp acceptance is established.

The atomically committed lighting record grows from 18-byte v1 and 30-byte v2
to 36-byte v7 (same length as v3–v6). v1–v5 manual seconds stay unchanged; v6 manual counts round up to whole seconds (minimum 2). Automatic v3–v5 seconds convert to 5 cycles per second; v6 counts and v5/v6 permissions are retained. Pre-v5 monitor permissions are cleared as before. Older firmware cannot read v7.

Host regressions exercise both build variants, strict API validation, migration,
freshness, arbitration, timing, restoration and the settings renderer. A real
ESP32-P4 build and physical acceptance require separate verification.


## 4.11: steering-wheel high-beam native handoff

The independent high-beam capability identifies standard Juniper and Highland
as button profiles even if a turn stalk is installed; Legacy Y/3 use the
existing stalk path. Unvalidated YL BODY routing is not enabled for AP beam.
The normal (non-bench) settings API permits the button profile to enable the
native handoff. There is **no new forced lamp TX on button profiles**: native
long press and fresh OEM latched feedback confirm the session, next press,
AP loss, feedback loss, OEM dip/fault and recovery clear it. The 2.5-second
minimum hold is a conservative local recognition filter, not a verified OEM
timer. Native OEM acknowledgement is still required. The same button is
reserved for OEM while the permission is set and AP is active, so the existing
strobe does not steal the hold/cancel gestures. Outside AP the existing strobe
remains available. No new state is persisted (only the existing permission).
The legacy stalk forced-beam path is unchanged except for the explicit
profile capability gate. Button mode does not substitute for OEM high beams
in AP/FSD software that refuses a native request. No vehicle validation of
this new path has been performed.


## 4.12 candidate: closed-course steering-wheel request

The course variant is a separate, explicitly identified engineering build for
real vehicles on a physically closed test course, not the isolated-bench
build. Ordinary builds retain the 4.11 button path and the Legacy path remains
unchanged in either variant. No route detection or public-road approval is
provided. A supervisor-controlled physical disconnect and closed-course
lighting test precautions are prerequisites for vehicle acceptance.

With the existing AP beam permission, a fresh released-to-pressed steering
wheel input toggles a test request. The request reuses the existing BODY
decision-frame writer, preserving the unrelated bits and checksum, but it
does not send synthetic steering-wheel button frames. It is therefore not
full equivalence with the stalk pulse train and lamp acceptance is unknown.
Each request is limited to five seconds. A fresh AP state, genuine button
sample, original BODY template and valid bilateral lamp status are required.
Fault, stale data, permission or profile change, transport recovery, turn
activity or failed transmission invalidates it. Another physical release and
press is required after cancellation. No runtime request is persisted.
The API distinguishes active test request from actual OEM-confirmed beam.
The build flag is off by default and must not be enabled in a normal release.
Host tests verify generated requests only, not physical lamp acceptance or
CAN timing. No real-vehicle testing has been completed.


## 4.13 candidate: long-running real-vehicle observation

In the course variant a physical short press toggles a session with no fixed
session duration. The session and elapsed time stay active while genuine
button, AP, BODY template and bilateral feedback remain fresh. Safety exits
remain unchanged. The elapsed counter accumulates monotonic 32-bit deltas in
a 64-bit total; API exposes elapsed whole seconds.

Unlike 4.12, the course writer runs only while the OEM latch and both lamp
reports confirm high beam. Before confirmation the session is observation
only; any subsequent native dip relinquishes writing for the remainder of
that session. A second press cancels; a fresh press can start a new session.
No synthetic button commands are emitted. This is **not** equivalent to
the legacy stalk forced override when the OEM chooses low beam.
The API reports session active, OEM-gated output allowance, relinquishment,
elapsed seconds and existing lamp/TX metrics separately. Host regression
exercises one hour of fresh samples and stop/recovery behavior. This does
not establish a one-hour physical test or on-car CAN timing. The normal
build and original Legacy stalk execution path remain unchanged.


## 4.14 candidate: current behavior (supersedes historical 4.11–4.13 notes)

Both AP input profiles use one session engine, without a fixed session limit.
The stalk outward edge and steering-wheel press edge are normalized to the
same toggle. Only fresh OEM high-beam confirmation admits output; a native
dip relinquishes output for the remainder of the session, not a retry. Fault,
stale reports, transport trouble, profile switch or AP loss end the session.
This is not equivalence to the former unconditional forced-beam behavior.
The course flag identifies the engineering build, not a route or safety check.

Historically, dynamic brake used complete ESP and IBST driver-apply enumerations, fresh
samples, agreement and an independent native brake-lamp signal. No output
on invalid input, startup, disagreement, stale data or ineligible drive state.
Hard-press mode stays saved for compatibility but is not calibrated and
does not request output. Diagnostics separate validity and requested state;
neither is a physical lamp acknowledgement.

Door warning and high-beam strobe share software admission for the switch
frame under the existing TX barrier, with bounded door gesture ownership.
This is not a guarantee about OEM or already-enqueued traffic, wire timing
or physical acknowledgement. Manual fog behavior and SmartShift configuration
are outside this change. Host tests do not substitute for vehicle acceptance.

## Lighting configuration v9

Earlier saved mode 2 values migrate to Off. The new hard profile requires
explicit selection. The lighting stats API reports ESP and IBST application,
hard trigger and request state independently of physical lamp acknowledgement.
