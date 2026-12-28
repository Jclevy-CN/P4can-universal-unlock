#pragma once

// Host-testable lighting helpers. Preserve unrelated OEM lighting decisions.
#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Target frame identifiers
// ---------------------------------------------------------------------------

static constexpr uint16_t LIGHTING_ID_VCLEFT_SWITCH = 0x3C2;  // bus 0
static constexpr uint16_t LIGHTING_ID_LEFTSTALK = 0x249;      // bus 0, F1 gesture
static constexpr uint16_t LIGHTING_ID_VEHICLE_CONTROL = 0x273;  // bus 1, F3
static constexpr uint16_t LIGHTING_ID_VCSEC_AUTH = 0x339;       // bus 1, F5
static constexpr uint16_t LIGHTING_ID_DAS_BODY = 0x3E9;         // bus 0, F4
// The two chassis frames the reference firmware reads the brake from
// (`0xd664` for 0x145, `0xd67c` for 0x39D). Both are CHASSIS frames there, so
// they are listened for on the chassis bus here too - the operator asked for the
// channel to match as well as the bits.
static constexpr uint16_t LIGHTING_ID_ESP_STATUS = 0x145;
static constexpr uint16_t LIGHTING_ID_IBST_STATUS = 0x39D;
// Rear-fog lamp state feedback. Receive-only: the car broadcasts it, the
// reference firmware only listens to it, and this firmware does the same.
static constexpr uint16_t LIGHTING_ID_REAR_FOG_LAMP = 0x3E3;      // bus 1, read-only
static constexpr uint16_t LIGHTING_ID_UI_VEHICLE_MODES = 0x284;   // bus 1, read-only

// ---------------------------------------------------------------------------
// Bit assignments
// ---------------------------------------------------------------------------

// 0x3C2 VCLEFT_SWITCH payload bytes 5, 6 and 7.
// The high-beam request replicated by F1 and F2 lives in d5 bits 7..6 of the
// MUX1 multiplex slot. One pull of the left stalk toward the driver raises that
// request for a single body-frame round and the body controller answers with a
// single high-beam flash (flash-to-pass). Holding the stalk the other way asks
// for a steady beam; that is a different request and is not generated here.
// Evidence: the TSL8 write block at 0x41a4 and its TSL9 twin at 0x41b0 set
// d5 = (d5 & 0x3F) | 0x80 and are only reached for the MUX1 payload, while
// neither image ever writes d6 bit5 - the previous assignment is retired.
// TODO(verify): an on-car capture of this module's own request frame is still
// outstanding.
static constexpr uint8_t LIGHTING_3C2_D5 = 5u;
static constexpr uint8_t LIGHTING_3C2_HIGH_BEAM_CLEAR_MASK = 0x3Fu;  // d5 bits 7..6
static constexpr uint8_t LIGHTING_3C2_HIGH_BEAM_SET = 0x80u;         // d5[7:6] = 0b10
static constexpr uint8_t LIGHTING_3C2_HIGH_BEAM_MUX_SLOT = 1u;       // d0 bits 1..0
// Byte 7 of a module-composed 0x3C2 is opaque: it is NOT a checksum and must be
// copied through verbatim. Stock mux0 frames carry 0x45, 0x55 or 0x85 and stock
// mux1 frames 0x80, and two frames with identical d0..d6 were captured carrying
// different byte-7 values, so it moves with hidden state this module cannot see.
static constexpr uint8_t LIGHTING_3C2_D7 = 7u;
// TODO(verify): byte6 bit4 is the "heads + high beam together" companion bit
// used only when byte25 bit2 asks for both lamps to strobe. In the reference
// image that write belongs to the turnProtocol 7/8 branch, so on this car
// (turnProtocol 4) it is inert and only kept for the opt-in toggle.
static constexpr uint8_t LIGHTING_3C2_BOTH_LAMPS_MASK = 0x10u;  // d6 bit4
static constexpr uint8_t LIGHTING_3C2_D6 = 6u;
// Manual rear-fog mirror: byte0 bit3 is the lamp mode the body controller
// publishes on the MUX1 slot. In the on-car capture the car's own rear-fog
// press leaves MUX1 29 55 00 00 00 00 00 80 behind while a front-fog press
// returns the identifier to the MUX0 payload, so raising bit3 on MUX1 is the
// same request the physical button makes - no 0x273 frame is involved.
static constexpr uint8_t LIGHTING_3C2_D0 = 0u;
static constexpr uint8_t LIGHTING_3C2_REAR_FOG_BUTTON_MASK = 0x08u;  // d0 bit3

// 0x273 UI_vehicleControl payload byte 2 (d2).
// TODO(verify): the task document specifies d2 bit7 (0x80) for
// UI_rearFogSwitch, while an earlier disassembly pass reported d0 bit3 and
// d2 bit7 in the same handler block. d2 bit7 is used here because it is the
// value the specification confirms.
static constexpr uint8_t LIGHTING_273_REAR_FOG_MASK = 0x80u;  // d2 bit7
static constexpr uint8_t LIGHTING_273_D2 = 2u;
// The reference merge layer (0x4ff259c6) copies the whole template and also
// writes byte0 with "bVar6 |= 3", which was mistaken here for an owner marker.
// byte0 is not a marker: per DBC BO_ 627 UI_vehicleControl it is
//   bit 0      UI_accessoryPowerRequest
//   bits 1..2  UI_lightSwitch (0 AUTO_SNA, 1 ON, 2 PARKING, 3 OFF)
// so OR-ing 0x03 asks the body controller for accessory power and flips the
// light switch from AUTO_SNA to ON on every single pulse frame. A twenty frame
// burst therefore spoofed twenty "power on, switch the lights on" requests; on
// the car that ended with the lights being switched off and the driver profile
// recall firing (0x285 UI_driverProfileRecall moved its index from 0x61/0x02 to
// 0x71/0x12, CAN_Research_Capture 11 segment 3 at t = 1097 ms, right after the
// 0x3E3 light status collapsed to 00 00 00 00 at t = 1024 ms). Every captured
// stock 0x273 frame carries d0 = 0x81 and never asks for a light switch change,
// so the burst now edits byte2 only and passes byte0 through untouched.
static constexpr uint8_t LIGHTING_273_D0 = 0u;

// 0x339 VCSEC_authentication: byte5 bit7 is the service-mode request.
// TODO(verify): the task document described a constructed frame (d5 = 0x80 and
// every other byte 0), but the real bus carries 05 F1 FE 00 80 02 80 08 and the
// reference state machine at 0x481351cc keeps the received template and only
// raises bit7 of byte5. Mirroring the live frame is therefore the safer edit;
// the all-zero shape is kept as the fallback for when no template was seen.
static constexpr uint8_t LIGHTING_339_D5 = 5u;
static constexpr uint8_t LIGHTING_339_SERVICE_MODE_MASK = 0x80u;
static constexpr uint8_t LIGHTING_339_D5_CLEAR_MASK = 0x7Fu;

// 0x284 UI_vehicleModes d0 bit3 = UI_serviceMode (DBC 644 `3|1@1+`). Same bit
// number as UI_factoryMode's byte, so the mask is spelled out rather than
// reusing a shift.
//
// The task note claimed this frame is DLC 4; the car actually broadcasts 8
// bytes (captured 30 00 00 00 40 08 <cnt> <sum> on both BODY and CHASSIS). The
// decoder therefore requires only one byte and never assumes a length, so both
// shapes are accepted.
static constexpr uint8_t LIGHTING_284_D0_SERVICE_MODE_MASK = 0x08u;

// F4 用到的 0x3E9 DAS_bodyControls 载荷字节下标。
//
// 车自身约每 500 ms 广播一次，实测载荷形如 F1 08 20 00 00 00 <cnt> <sum>：
// d6 的 bit7..4 是每帧 +1 的滚动计数器（0xF0 之后回绕到 0x00），d7 是加和校验，
// d1 静止时为 0x08。车身控制器会丢弃「计数器没有前进」的镜像帧，所以本模块每次
// 组帧前都要先把 d6 的计数器推进一格，再重算 d7。
//
// Dynamic braking modifies only the brake bit, counter and checksum.
static constexpr uint8_t LIGHTING_3E9_D2 = 2u;
// DBC 1001 DAS_dynamicBrakeLightRequest = 22|1 -> d2 bit6. This is the whole
// of the reference "dynamic brake light": the module only raises the request
// bit and the body controller runs the flash pattern itself.
static constexpr uint8_t LIGHTING_3E9_DYNAMIC_BRAKE_MASK = 0x40u;

// 0x3E3 rear-fog lamp state, receive-only. Byte 1 bit 0 is the lamp the car
// reports after a 0x273 d2 bit7 request; the reference firmware reads it and
// never writes the frame, so this module only mirrors it for the panel.
static constexpr uint8_t LIGHTING_3E3_D1 = 1u;
static constexpr uint8_t LIGHTING_3E3_LAMP_MASK = 0x01u;

// ---------------------------------------------------------------------------
// Configuration decode (cfg[n] = App byte(24 + n))
// ---------------------------------------------------------------------------

// What a strobe beat asks its caller to do. IDLE means "write nothing at all".
// The high-beam strobe keeps reporting these through lightingHs2BeatState.
static constexpr uint8_t LIGHTING_HS_STATE_IDLE = 0u;
static constexpr uint8_t LIGHTING_HS_STATE_ON = 1u;
static constexpr uint8_t LIGHTING_HS_STATE_OFF = 2u;


struct LightingConfigPure {
  uint8_t rearFogStrobe;  // cfg[7] bit6: gate the 0x273 d2 bit7 flash burst
  // cfg[7] bit7 is retired. It used to select a separate "pilot pulse" sender for
  // the same 0x273 d2 bit7 request; the owner had it removed, and the 20-flash
  // burst above is now the single rear-fog sender. The bit is neither decoded nor
  // written any more, so saving settings clears whatever an older build left.
  uint8_t maintenance;    // cfg[4] bit3
  // cfg[7] exactly as it was read. Only bit6 is owned by this firmware (the
  // rear-fog strobe gate); everything else is the operator's App image and must
  // survive a decode/encode round trip untouched.
  uint8_t raw7;

  // Legacy config adapter: only OFF (0) and light press (1).
  uint8_t dynHighLamp;
  // cfg[2] bit0: the high-beam strobe ("远光爆闪"). It holds the stalk pulled
  // (high beam latched on) and flips one release frame every 70 ms so the beam
  // goes dark for 70 ms. The arm/disarm gesture is three quick stalk pulls to
  // start and one more pull to stop, handled in lighting_features.h. It owns the
  // whole 0x249 writer while it is on.
  bool hsStrobe2;
};

// cfg holds at least 10 bytes (cfg[0] = App byte24 ... cfg[9] = App byte33).
static inline LightingConfigPure lightingConfigDecodePure(const uint8_t cfg[10]) {
  LightingConfigPure out = {};
  if (cfg == nullptr) return out;
  out.rearFogStrobe = (uint8_t)((cfg[7] >> 6) & 0x01u);
  out.raw7 = cfg[7];
  out.maintenance = (uint8_t)((cfg[4] >> 3) & 0x01u);
  out.dynHighLamp = (cfg[5] & 0x03u)==1u?1u:0u;
  out.hsStrobe2 = (cfg[2] & 0x01u) != 0u;
  return out;
}

// Encode back to the three bytes the decoder reads, so the web layer can keep
// a single shared representation with the App/BLE contract.
static inline void lightingConfigEncodePure(const LightingConfigPure &in, uint8_t cfg[10]) {
  if (cfg == nullptr) return;
  // cfg[1] is now App-owned. Bits0..1 used to hold the strobe speed level and
  // bit3 the FSD forced high-beam switch; both features are gone, so neither is
  // written any more. Bit2 (the retired low-beam follow gate) is the exception:
  // it is written 0, so a profile saved by a build that still had that feature
  // can never bring the behaviour back. Every other bit survives the round trip
  // exactly as it was read.
  cfg[1] = (uint8_t)(cfg[1] & (uint8_t)~0x04u);
  cfg[4] = (uint8_t)((cfg[4] & (uint8_t)~0x08u) | ((in.maintenance & 0x01u) ? 0x08u : 0x00u));
  cfg[7] = (uint8_t)((in.raw7 & (uint8_t)~0x40u) |
                     ((in.rearFogStrobe & 0x01u) << 6));
  // cfg[9] is no longer interpreted at all (the old brake pulse train is gone).
  cfg[5] = in.dynHighLamp==1u?1u:0u;
  cfg[2] = (uint8_t)((cfg[2] & (uint8_t)~0x01u) | (in.hsStrobe2 ? 0x01u : 0x00u));
}

// ---------------------------------------------------------------------------
// Enable gates. Every feature is independently gated and a gate that is shut
// must produce no extra transmission at all.
// ---------------------------------------------------------------------------

// Rear-fog path A: cfg byte31 bit6 - mirror the physical button on 0x3C2 MUX1.
static inline bool lightingRearFogEnabledPure(uint8_t cfg7) {
  return (cfg7 & 0x40u) != 0u;
}

// F5: cfg byte28 bit3.
static inline bool lightingMaintenanceEnabledPure(uint8_t cfg4) {
  return (cfg4 & 0x08u) != 0u;
}

// ---------------------------------------------------------------------------
// F1 high-beam strobe gesture: three quick stalk pulls start a flash train; a
// single further pull cancels it
// ---------------------------------------------------------------------------

// Three pulls within three seconds start the train. The window comes from the
// reference firmware, which uses a 3000 ms second-action timer for the same
// gesture (see the decompiled high-beam handler); 1500 ms was a
// guess made before that timer was found and is now too short on a real car.
static constexpr uint32_t LIGHTING_HS_WINDOW_MS = 3000u;
static constexpr uint8_t LIGHTING_HS_PULLS_REQUIRED = 3u;
// A pull is a rising edge; the stalk rests in the idle position between pulls.
// Three is the operator's own count (the app binds btn 72, "拉3次");
// two was our earlier reading of the reference firmware and fires far too
// easily when a single push bounces.
static constexpr uint32_t LIGHTING_HS_EDGE_GUARD_MS = 40u;
// A single pull cancels a running train, but only once the gesture that started
// it has settled: the next pull of the triple-pull arrives ~200 ms after the
// previous one and must not cancel the train it just armed.
static constexpr uint32_t LIGHTING_HS_CANCEL_GUARD_MS = 600u;

// Where the pull is read from on 0x249 SCCM_leftStalk.
//
// Payload byte 1 bits 7..4, not byte 2 bits 3..0. Three independent sources
// agree on this:
//   * The reference firmware decodes the direction as `(d1 >> 4) & 3` and maps
//     it onto event codes 67..70 (TSL8 at 0x48004938, TSL9 at the twin site).
//     A two-bit mask only fits a four-valued field.
//   * The official Tesla CAN database lists TWO separate signals in this frame:
//     `SCCM_highBeamStalkStatus` = IDLE/PULL/PUSH/SNA (four values, two bits)
//     and `SCCM_turnIndicatorStalkStatus` = ten values (four bits). The field
//     read here is the former, so the semantic is PULL, not "turn stalk up".
//   * The project's own on-car-validated 0x229 builder already puts its
//     position nibble in byte 1 bits 7..4 (continuous_ap_fsm_pure.h), and its
//     parser reads it back the same way.
//
// The old code read `data[2] & 0x0F`, which is a nibble that is 0x00 in all
// 738 captured frames of this car and in every captured frame of the four
// fresh captures. The gesture could therefore never arm, which is exactly the
// symptom reported on the car.
static constexpr uint8_t LIGHTING_249_DIR_BYTE = 1u;
static constexpr uint8_t LIGHTING_249_DIR_SHIFT = 4u;
static constexpr uint8_t LIGHTING_249_DIR_MASK = 0x03u;
// 0x249 is the SCCM frame; byte 2 bits 3..0 is not the stalk direction.
static constexpr uint8_t LIGHTING_249_HIGH_BEAM_IDLE = 0u;  // resting position
static constexpr uint8_t LIGHTING_249_HIGH_BEAM_PULL = 1u;  // toward the driver
// Pushing the stalk away from the driver is the latching high-beam position, the
// one the owner asked for ("external push starts the forced high beam"). DBC
// `VAL_ 585 SCCM_highBeamStalkStatus 0 IDLE 1 PULL 2 PUSH 3 SNA`, so it is the
// remaining value 2. Our own injected request only ever raises PULL (bit 4), so
// the car can never echo a PUSH back at us.
//
// TODO(verify): PUSH was never observed in any capture of this car. Every one of
// the four 2026-11 captures carries only IDLE (0) and PULL (1) on
// SCCM_highBeamStalkStatus, because the owner was flashing, not latching. The
// value comes from the DBC enum alone, so it is wired but unproven on hardware.
static constexpr uint8_t LIGHTING_249_HIGH_BEAM_PUSH = 2u;
// The request this module injects is byte 1 bit 4. The reference firmware decodes
// the action as `(d1 >> 4) & 3` with 1 = PULL, and the frame checksum only covers
// the HIGH nibble of d1 (plus d2, d3), so raising bit 4 and recomputing byte 0 is
// exactly what the car's own SCCM frame carries on a physical pull. The low
// nibble of d1 is the rolling counter and must keep its sampled value.
static constexpr uint8_t LIGHTING_249_PULL_BIT = 0x10u;

// How long after transmitting a 0x249 request a received stalk frame may still
// be recognised as our own echo. One body-bus round is ~50 ms, and our own
// request is emitted at most twice per round, so 120 ms covers the loopback with
// room to spare without swallowing the driver's next pull.
static constexpr uint32_t LIGHTING_249_SELF_ECHO_MS = 120u;

// The reference firmware's forced-high-beam gate chain ends with "the 0x118
// timestamp is younger than 1001 ms" - i.e. the car itself is alive and talking,
// not "Autopilot is engaged". This module had substituted gateAPActive for it,
// which is a stricter condition the reference does not have; the operator asked
// for the reference behaviour, so this is that freshness test expressed on the
// same 0x118 sample the gear decision already uses.
static constexpr uint32_t LIGHTING_VEHICLE_FRESH_MS = 1001u;

static inline bool lightingVehicleFreshPure(uint32_t lastFrameMs, uint32_t nowMs) {
  return lastFrameMs != 0u && (uint32_t)(nowMs - lastFrameMs) < LIGHTING_VEHICLE_FRESH_MS;
}
static inline uint8_t lightingStalkDirPure(const uint8_t data[8]) {
  return (uint8_t)((data[LIGHTING_249_DIR_BYTE] >> LIGHTING_249_DIR_SHIFT) &
                   LIGHTING_249_DIR_MASK);
}

// ---------------------------------------------------------------------------
// Strobe 2: hold the stalk pulled and flip to a release every 70 ms
// ---------------------------------------------------------------------------
//
// The first strobe replays the reference firmware's burst: three PULL frames
// 20 ms apart, then idle, and it depends on the lamp controller latching the
// burst. This second feature is the operator's own idea and works the other way
// round: keep the stalk pulled so the high beam is commanded ON continuously,
// then keep flipping the level so the beam goes dark for one half of the cycle
// and stays lit for the other. The beam therefore sees a square wave that never
// leaves the stalk idling long enough to be read as "off" by the body.
//
// One half of the cycle. The owner set both halves to 70 ms (2026-11-16, "every
// 70 ms dark, dark lasting 70 ms"), i.e. a 140 ms cycle at ~7.1 Hz, up from the
// 200 ms / 5 Hz square wave this shipped with. 70 is deliberately not a multiple
// of the 20 ms assertion grid, so the service sends a frame the instant the level
// flips instead of waiting for the next grid slot; otherwise one half would come
// out 80 ms and the other 60 ms. See lightingServiceHs2 in lighting_features.h.
static constexpr uint32_t LIGHTING_HS2_HOLD_MS = 70u;

struct LightingHs2Pure {
  uint32_t lastEdgeMs;  // when the current half cycle started
  uint32_t armedAtMs;   // when a stalk gesture raised the switch; 0 = panel
  bool pull;            // true: the half cycle holds PULL, false: holds IDLE
  bool armed;           // RAM-only master switch
};

static inline void lightingHs2ResetPure(LightingHs2Pure &s) {
  s = LightingHs2Pure{};
}

// Arm from "the first half is the lit one", so the very first frame the writer
// emits after the switch is thrown is a PULL. `armedAtMs` records when a stalk
// gesture did it, so a single pull cannot cancel the train it just started; a
// panel arm passes 0 and is therefore cancellable at once.
static inline void lightingHs2ArmAtPure(LightingHs2Pure &s, uint32_t nowMs) {
  s.armed = true;
  s.pull = true;
  s.lastEdgeMs = (nowMs != 0u) ? nowMs : 1u;
  s.armedAtMs = nowMs;
}

static inline void lightingHs2ArmPure(LightingHs2Pure &s, uint32_t nowMs) {
  lightingHs2ArmAtPure(s, nowMs);
  s.armedAtMs = 0u;
}

static inline void lightingHs2DisarmPure(LightingHs2Pure &s) {
  s.armed = false;
  s.pull = false;
  s.lastEdgeMs = 0u;
  s.armedAtMs = 0u;
}

static inline bool lightingHs2RunningPure(const LightingHs2Pure &s) {
  return s.armed;
}

// true = assert PULL on this tick, false = assert the released (dark) level.
// The flip happens on the wall clock, not on how often the service happens to be
// called, so a slow tick can never stretch one half of the cycle.
static inline bool lightingHs2LevelPure(LightingHs2Pure &s, uint32_t nowMs) {
  if (!s.armed) return false;
  if (s.lastEdgeMs == 0u) {
    s.lastEdgeMs = (nowMs != 0u) ? nowMs : 1u;
    s.pull = true;
    return true;
  }
  if ((uint32_t)(nowMs - s.lastEdgeMs) >= LIGHTING_HS2_HOLD_MS) {
    s.lastEdgeMs = nowMs;
    s.pull = !s.pull;
  }
  return s.pull;
}

// ---------------------------------------------------------------------------
// High-beam strobe gesture: three quick stalk pulls arm it, one more stops it
// ---------------------------------------------------------------------------

// A pull is a rising edge of the high-beam stalk (0x249 d1 bits7..4 == PULL).
// Three of them inside LIGHTING_HS_WINDOW_MS arm the strobe; a single pull while
// it runs stops it again. The owner asked for exactly this on 2026-11-16: the
// strobe is the only high-beam strobe left, so the gesture belongs to it and is
// always live - there is no separate enable bit any more. The reference
// firmware arms on the second pull (`481019b0`: first PULL stores a timestamp
// and sets state 2, second within 3000 ms sets state 5 open, release sets 4);
// the third pull is the operator's own count, because two fires far too easily
// when a single push bounces.
struct LightingHsTriplePullPure {
  uint8_t pulls;
  uint32_t windowStartMs;
  uint32_t lastEdgeMs;
};

// What one gesture edge asks the caller to do.
static constexpr int8_t LIGHTING_HS_ACTION_NONE = -1;
static constexpr int8_t LIGHTING_HS_ACTION_DISARM = 0;
static constexpr int8_t LIGHTING_HS_ACTION_ARM = 1;

static inline void lightingHsTriplePullResetPure(LightingHsTriplePullPure &s) {
  s = LightingHsTriplePullPure{};
}

// Feed one stalk rising edge. `master` is the current strobe switch state and
// `armedAtMs` when it was raised, so a pull that arrives only ~200 ms after the
// one that armed the train cannot immediately be read as the closing pull.
static inline int8_t lightingHsGestureFeedPure(LightingHsTriplePullPure &s, uint32_t nowMs,
                                               bool upPullEdge, bool master,
                                               uint32_t armedAtMs) {
  if (!upPullEdge) return LIGHTING_HS_ACTION_NONE;
  if (s.pulls != 0u && (uint32_t)(nowMs - s.lastEdgeMs) < LIGHTING_HS_EDGE_GUARD_MS) {
    return LIGHTING_HS_ACTION_NONE;
  }
  s.lastEdgeMs = nowMs;
  // Running train: one pull closes it, but only once the opening gesture has
  // settled (`LIGHTING_HS_CANCEL_GUARD_MS` after the switch went up).
  if (master) {
    if (armedAtMs != 0u && (uint32_t)(nowMs - armedAtMs) < LIGHTING_HS_CANCEL_GUARD_MS) {
      s.pulls = 0u;
      return LIGHTING_HS_ACTION_NONE;
    }
    s.pulls = 0u;
    return LIGHTING_HS_ACTION_DISARM;
  }
  if (s.pulls == 0u || (uint32_t)(nowMs - s.windowStartMs) > LIGHTING_HS_WINDOW_MS) {
    s.pulls = 0u;
    s.windowStartMs = nowMs;
  }
  s.pulls++;
  if (s.pulls < LIGHTING_HS_PULLS_REQUIRED) return LIGHTING_HS_ACTION_NONE;
  s.pulls = 0u;
  return LIGHTING_HS_ACTION_ARM;
}

// ---------------------------------------------------------------------------
// F3 后雾灯手势：按住右滚轮的同时，把左滚轮向下滚。
// 判据是瞬时电平——松手立刻停止，不做任何锁存。
// ---------------------------------------------------------------------------

static constexpr uint8_t LIGHTING_3C2_RIGHT_BUTTON_BYTE = 1u;   // d1 bit4-5
static constexpr uint8_t LIGHTING_3C2_RIGHT_BUTTON_SHIFT = 4u;  // d1 bit4-5
static constexpr uint8_t LIGHTING_3C2_RIGHT_BUTTON_ON = 2u;     // VCLEFT_SWITCH_ON
static constexpr uint8_t LIGHTING_3C2_LEFT_WHEEL_BYTE = 2u;     // d2 six-bit signed
static constexpr uint8_t LIGHTING_3C2_MUX_BYTE = 0u;
static constexpr uint8_t LIGHTING_3C2_MUX1 = 1u;

static inline int8_t lightingDecodeSignedSixBitPure(uint8_t raw) {
  const uint8_t v = (uint8_t)(raw & 0x3Fu);
  return (v & 0x20u) != 0u ? (int8_t)(v | 0xC0u) : (int8_t)v;
}

// 「右滚轮被按住」判的是 d1 的 bit5..4：本工程自己的 Continuous-AP 点击构帧
// （continuousApBuildClickPure）写的正是这个字段，它的解析侧
// （continuousApDecodeFramePure 的 `(d1 >> 4) & 3`）读的也是同一段，且已在
// 实车上验证过。「左滚轮向下滚」判的是 d2 的六位有符号刻度，tsl9InputApplyCommandPure
// 往里写 LEFT_VOLUME 刻度。
// 上一版把右滚轮判在 d5 的 bit5..4 —— 而实车 394 帧 MUX1 里那半个字节恒为
// 0x00，所以这个手势在这台车上永远触发不了。
static inline bool lightingRearFogGesturePure(const uint8_t data[8], bool mux1Only) {
  if (data == nullptr) return false;
  if (mux1Only && (uint8_t)(data[LIGHTING_3C2_MUX_BYTE] & 0x03u) != LIGHTING_3C2_MUX1) return false;
  const uint8_t rightButton =
      (uint8_t)((data[LIGHTING_3C2_RIGHT_BUTTON_BYTE] >>
                 LIGHTING_3C2_RIGHT_BUTTON_SHIFT) &
                0x03u);
  if (rightButton != LIGHTING_3C2_RIGHT_BUTTON_ON) return false;
  return lightingDecodeSignedSixBitPure(data[LIGHTING_3C2_LEFT_WHEEL_BYTE]) < 0;
}

// 后雾灯频闪的半周期（每个电平边沿之间的间隔）。
//
// 变更历史：最初用 250 ms/半周期（约 2 Hz，第一个凭经验取的值），车主反馈
// 「太慢」；改成 50 ms 后车主反馈「太快」；当前取 100 ms。
//
// 取值依据：车身总线两帧 0x249 / 0x3C2 都是约 50 ms 一轮，100 ms 相当于两个
// 车身总线往返，节奏比车自身的 20 Hz 调度慢一半，不会和它抢拍。车自身广播
// 0x273 的周期是 500 ms，所以整段频闪完全落在我们自己发的帧里，不会被车的
// 原生更新覆盖掉。
//
// TODO(calibrate)：100 ms 来自车主实车观感，不是对灯实际响应时间的测量值。
// 换车型或换灯具后需要用实车重新确认。
static constexpr uint32_t LIGHTING_REAR_FOG_HALF_PERIOD_MS = 100u;

// 每次触发闪几下（车主指令：从原来的 5 下改为 20 下）。
// 现在后雾灯只有「频闪」这一条发送路径，所以全工程只有这一个计数。
static constexpr uint8_t LIGHTING_REAR_FOG_FLASHES = 20u;

// 拿不到帧模板时的放弃时限：车没接、总线上没有真帧时帧池永远是空的，如果不
// 设上限就会无限重试；而「正在闪」这个标志一旦卡住，下一次按键会被 409 挡掉。
// 计时从「第一个被拒绝的边沿」开始算，与本次要闪多少下无关。
static constexpr uint32_t LIGHTING_REAR_FOG_STALL_MS = 5000u;

// 20 下 = 40 个半周期，按 100 ms 算约 4 秒发完。边沿计数用的是 uint8_t，
// 这里静态保证不会溢出。
static_assert(LIGHTING_REAR_FOG_FLASHES * 2u <= 255u,
              "burst edge counter is a uint8_t");

// Dynamic brake detection is implemented in lighting_brake_state_pure.h.

static inline void lightingApplyDynamicBrakePure(uint8_t data[8], bool on) {
  if (data == nullptr) return;
  if (on) {
    data[LIGHTING_3E9_D2] =
        (uint8_t)(data[LIGHTING_3E9_D2] | LIGHTING_3E9_DYNAMIC_BRAKE_MASK);
  } else {
    data[LIGHTING_3E9_D2] =
        (uint8_t)(data[LIGHTING_3E9_D2] & (uint8_t)~LIGHTING_3E9_DYNAMIC_BRAKE_MASK);
  }
}

// ---------------------------------------------------------------------------
// F5 maintenance mode request state machine
//
// REQUESTED -> APPLIED only on a vehicle confirmation ((BODY, 0x284) d0 bit3).
// REQUESTED -> BLOCKED after LIGHTING_MAINT_MAX_ATTEMPTS transmits with no
// confirmation. A successful transmit is not success: it only means the
// request left the controller.
// ---------------------------------------------------------------------------

enum LightingMaintStatePure : uint8_t {
  LIGHTING_MAINT_IDLE = 0,
  LIGHTING_MAINT_REQUESTED,
  LIGHTING_MAINT_APPLIED,
  LIGHTING_MAINT_BLOCKED,
};

// The confirmation is (BODY, 0x284) d0 bit3 - see LIGHTING_ID_UI_VEHICLE_MODES.
// 2000 ms is the retry window: at most LIGHTING_MAINT_MAX_ATTEMPTS transmits,
// then the state machine reports BLOCKED instead of claiming success.
static constexpr uint32_t LIGHTING_MAINT_CONFIRM_TIMEOUT_MS = 2000u;
static constexpr uint8_t LIGHTING_MAINT_MAX_ATTEMPTS = 2u;

struct LightingMaintPure {
  uint8_t state;
  uint8_t attempts;
  uint32_t sentMs;
  bool pending;  // the App request is latched until it is applied or blocked
};

static inline void lightingMaintResetPure(LightingMaintPure &s) { s = LightingMaintPure{}; }

// Mirror the live 0x339 template and raise d5 bit7 - every other byte, including
// the low bits of d5, is passed through untouched. A null template falls back to
// the documented all-zero shape so a bench run without a car still produces a
// well-formed frame.
static inline void lightingMaintCompose339Pure(const uint8_t stock[8], uint8_t out[8]) {
  if (out == nullptr) return;
  if (stock != nullptr) memcpy(out, stock, 8);
  else memset(out, 0, 8);
  out[LIGHTING_339_D5] =
      (uint8_t)((out[LIGHTING_339_D5] & LIGHTING_339_D5_CLEAR_MASK) |
                LIGHTING_339_SERVICE_MODE_MASK);
}

static inline void lightingMaintBuild339Pure(uint8_t out[8]) {
  lightingMaintCompose339Pure(nullptr, out);
}

// Precondition: maintenance enabled, P gear (not driving), request latched.
// TODO(verify): the "vehicle not running" precondition is mapped to the parked
// gate plus the absence of a running vehicle state, pending bench confirmation.
static inline bool lightingMaintGatePure(bool cfgEnabled, bool parked, bool requestPending) {
  return cfgEnabled && parked && requestPending;
}

static inline void lightingMaintArmPure(LightingMaintPure &s, uint32_t nowMs) {
  s.pending = true;
  s.state = LIGHTING_MAINT_REQUESTED;
  s.attempts = 0u;
  s.sentMs = nowMs;
}

static inline void lightingMaintMarkSentPure(LightingMaintPure &s, uint32_t nowMs) {
  s.attempts++;
  s.sentMs = nowMs;
}

// Returns true when the frame must be (re)sent on this tick.
//
// The attempts cap matters: without it this predicate stays true forever once
// the first retry is due, the caller re-sends instead of ticking, and the state
// machine can never reach BLOCKED. It was harmless only while a successful
// transmit jumped straight to APPLIED; now that APPLIED requires a vehicle
// confirmation, an uncapped retry loop would spin at the timeout rate and the
// panel would sit on "requested" with no way to report the failure.
static inline bool lightingMaintShouldSendPure(const LightingMaintPure &s, uint32_t nowMs) {
  if (s.state != LIGHTING_MAINT_REQUESTED) return false;
  if (s.attempts >= LIGHTING_MAINT_MAX_ATTEMPTS) return false;
  if (s.attempts == 0u) return true;
  return (uint32_t)(nowMs - s.sentMs) >= LIGHTING_MAINT_CONFIRM_TIMEOUT_MS;
}

static inline void lightingMaintTickPure(LightingMaintPure &s, uint32_t nowMs) {
  if (s.state != LIGHTING_MAINT_REQUESTED) return;
  if (s.attempts >= LIGHTING_MAINT_MAX_ATTEMPTS &&
      (uint32_t)(nowMs - s.sentMs) >= LIGHTING_MAINT_CONFIRM_TIMEOUT_MS) {
    s.state = LIGHTING_MAINT_BLOCKED;
    s.pending = false;
  }
}

static inline void lightingMaintClearPure(LightingMaintPure &s) {
  s = LightingMaintPure{};
  s.state = LIGHTING_MAINT_IDLE;
}
