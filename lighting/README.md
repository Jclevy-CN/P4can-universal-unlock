# Lighting features

## Assisted-driving high beam

The default-off v10 setting uses byte 1 of the 36-byte record. All older
records migrate with permission off. A fresh engaged AP state and an actual
PUSH or button edge are required. A second accepted edge or leaving AP ends
the run. A settings commit stops active requests. This can override automatic
dimming. Use only for isolated bench or closed-course tests.

Behavior baseline: [AmenYang af246015](https://github.com/AmenYang/P4-CAN-Universal-v3.35.3/tree/af2460151a1445283716839f0924e5c237f98fd5/lighting).
The BODY request shares 0x3E9 with dynamic braking. Stalk vehicles use
four 0x249 PUSH requests per group, at least 10 ms apart, with 300 ms
between group starts, 20 groups and a 1200 ms cooldown. Button vehicles
use 0x3C2 MUX1 while the lamp is not reported lit, including when feedback
is absent. A 0x3F5 or 0x3F6 report is fresh for 600 ms. State in the UI
describes software demand and does not confirm physical light output.
The local profile gate, TX barrier, switch arbiter and strobe priority
remain active. No other AmenYang gestures are enabled by this setting.

To compare AP decisions with the pinned checkout, set AMEN_ROOT to its root and run

```sh
g++ -std=c++17 -I. -I"$AMEN_ROOT/lighting" tests/test_ap_beam_reference.cpp -o /tmp/p4-ap-compare
/tmp/p4-ap-compare
```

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
commands have priority.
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

Strobe input follows the high-beam hardware profile independently of the turn signal stalk. The rear-fog gesture remains separate.

All sends use the final TX barrier and physical BODY bus, respect administrative
hold / passive USB mode / controller availability / recovery epochs / applicable
non-Summon admission, and never mutate a received buffer. Only a successful
enqueue advances TX counters. Settings use the existing
features namespace and transactional lighting records, and are cleared by existing reset operations.
The extra task runs every 5 ms; all three physical RX routes feed the observer.

GET /api/lighting/stats reports settings, strobe state and enqueue counters.
POST /api/lighting/update accepts apForcedHighBeam=0|1, highBeamStrobe=0|1,
rearFogStrobe=0|1 and/or dynamicBrakeMode=0|1|2.
Running sequences are never restored after reboot, recovery or transport hold.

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
100%/60% day/night levels. Older records migrate to panels only, retaining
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
day/night uses the lower configured value. The only source is CHASSIS
0x2D3 (UI_solarData, DLC 8), UI_isSunUp at bit 25, length 2 Intel.
0 selects night, 1 selects day. Reserved/SNA, missing or expired samples
select the fallback. The 30 s timeout is provisional pending vehicle captures.
This follows sunrise/sunset and cannot detect tunnels or garages.
Normal firmware retains legacy turn output semantics while no scoped
warning or release is active. During a warning, only the opposite side can show an enabled
turn effect (BODY 0x3E2 left, 0x3E3 right). The warning takes priority even
if a baseline is missing. Release uses per-zone OEM values before legacy
turn output resumes.
No hardware validation of candidate target routing, physical color restoration,
or timing has been performed. The v7 configuration introduces explicit normal-output opt-in.
Diagnostics distinguish warning zones, compatible baseline zones, enqueued
ownership by effect, relinquished and expired regions (not lamp feedback).

Rapid-deceleration detection uses the existing CHASSIS 0x118 acceleration mapping
(signed 12-bit at bit 52, 0.01 m/s²) in D. Only consecutive valid frames
at or beyond the negative threshold for the full confirmation period qualify.
Counter discontinuities or gaps over 50 ms restart confirmation. PARTY 0x257
only qualifies starting speed and must stay fresh (200 ms). Both frames
require an additive checksum. Pedal input is optional. The bit mapping follows this project's brake
decoder and ESP32-P4-3Can core/vehicle_state.h. The reviewed openDBC
tesla_model3_party.dbc and model3dbc Model3CAN.dbc omit this field.
Verify sign, scale and routing on recorded vehicle data before enabling.
Physical lamp behavior remains unvalidated.

DI_vehicleSpeed uses raw * 0.08 - 40 km/h. Negative values are counted
separately and still cancel confirmation. Raw 4095 means unavailable.
The three speed SNA counters use the latest checksum-valid CHASSIS 0x118
gear within 500 ms. Missing, invalid or stale gear is unknown. This
context never authorizes output. A speed fault displays its raw and decoded
values only when the speed payload passed length and checksum checks.

The read-only fogAutoComparison object uses consecutive windows ending
at the first accepted speed sample at least 200 ms after the start.
speedX100 is (start km/h - end km/h) / (3.6 * elapsed seconds) times 100.
accelX100 averages negated 0x118 acceleration over the same interval,
holding each sample until the next one. deltaX100 is accelX100 minus
speedX100. An invalid acceleration interval suppresses the pair but
allows a speed-only window. Rejected speed samples restart the window.
Peak is the paired window with the largest positive speed-derived
deceleration in the current observation epoch. It is not an event count.
No comparison result is used for actuation. The threshold selector spans
0.5 to 8.0 m/s², default 2.0. Gentle slowing can meet low thresholds.

Both diagnostics are available in normal firmware. Blind ambient output may be
explicitly enabled on a valid configured profile with supported standard BODY
control topology; setup, profile errors and unsupported topology inhibit output.
Automatic fog has an independent default-off opt-in on the configured standard
BODY topology for closed-course testing; do not enable on public roads. Standalone
scoped turn effects require P4_LIGHTING_ISOLATED_BENCH. The flag does
not verify physical isolation. Candidate blind routing remains supplemental and
unvalidated on hardware.
Manual/OEM lighting takes precedence over the simulated automatic fog request.
Manual rear fog retains the original 2–15 second setting, gesture and time backstop. Automatic fog alone uses per-event 1–30 complete cycles (default 5), with a minimum starting speed selectable from 10 to 120 km/h (default 10). The threshold ranges from 2.0 to 8.0 m/s² (default 2.0), and the continuous confirmation period from 100 to 800 ms (default 200 ms). Valid saved values survive upgrades. The remaining automatic queue saturates at 30 cycles while retaining phase. Distinct deceleration episodes may append at the configured 1–60 s cooldown (default 10 s); an ongoing episode cannot repeatedly append. Automatic has no fixed total duration; a no-progress watchdog and bounded OFF attempt remain. Enqueued edges are not physical lamp feedback.
No road-use compliance or physical lamp acceptance is established.

The atomically committed lighting record grows from 18-byte v1 and 30-byte v2
to 36-byte v7 (same length as v3–v6). v1–v5 manual seconds stay unchanged; v6 manual counts round up to whole seconds (minimum 2). Automatic v3–v5 seconds convert to 5 cycles per second; v6 counts and v5/v6 permissions are retained. Pre-v5 monitor permissions are cleared as before. Older firmware cannot read v7.

Host regressions exercise both build variants, strict API validation, migration,
freshness, arbitration, timing, restoration and the settings renderer. A real
ESP32-P4 build and physical acceptance require separate verification.


## Lighting configuration v9

Earlier saved mode 2 values migrate to Off. The new hard profile requires
explicit selection. The lighting stats API reports ESP and IBST application,
hard trigger and request state independently of physical lamp acknowledgement.


### Automatic fog rejection diagnostics

The existing `fogAutoRejected` total remains compatible. `fogAutoDiagnostic`
reports receive counts per source, exactly one primary reason per rejected
sample (length, unavailable, checksum, range, counter, timestamp, elapsed
interval, plausibility as applicable), last reason and age, plus separate
non-D field observations, duplicates, tolerated speed gaps and coalesced speed
samples. If a sample has multiple faults, a deterministic primary reason is
chosen. Non-D fields aren't counted as rejected under the existing policy;
they are not proof of valid checksums. Diagnostics are reset alongside the
existing automation state on configuration apply or transport epoch change.
No trigger, validity, timing, priority or output rules change.

The dashboard separates signal-unavailable (checksum-valid SNA) samples from
other rejected samples. `fogAutoUnavailableSamples` and
`fogAutoAbnormalSamples` sum to the legacy `fogAutoRejected` total modulo
32-bit counters. The latest abnormal and latest unavailable samples have
independent reasons and ages, so repeated SNA cannot hide the last fault.
A checksum-invalid speed frame is classified as a checksum error even if its
raw speed field equals SNA. All SNA frames are still rejected and break
confirmation exactly as before; this changes diagnostics only.

### Ordinary OEM refresh and blind intent

The live verified blind intent remains independent from per-zone OEM
baselines and module enqueue ownership. A genuine OEM refresh still updates
the restoration baseline and relinquishes module ownership. If the refreshed
command already matches the exact requested blind presentation, the engine
does not enqueue a redundant request for that region. Conflicting OEM commands
continue to supersede previous enqueue ownership; existing follow-window,
freshness, OFF/SNA, high-frequency and transport safety rules remain unchanged.
The stats API distinguishes `blindIntentZones`, `blindEnqueuedZones` and
`blindOemMatchingZones`; these are command/intent states, not lamp feedback.
