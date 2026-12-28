#pragma once
#include "gear_shift_policy_pure.h"

// Saved speedBus is a physical port; observers use logical CHASSIS slot 1.
inline uint8_t gearShiftExpectedSpeedBus(bool yl) { return yl ? 2u : 1u; }
inline bool gearShiftSpeedBusSupported(bool yl, uint8_t physical) {
  return physical == gearShiftExpectedSpeedBus(yl);
}
inline uint8_t gearShiftSpeedLogicalBus(bool yl, uint8_t physical) {
  return gearShiftSpeedBusSupported(yl, physical) ? 1u : 255u;
}

namespace gearshift {
// Keep Prerealease responsible for protocol selection, wire format, timing,
// confirmations and retry accounting. Only the guarded entry is public.
class LiteExecutionEngine final : private ExecutionEngine {
 public:
  using ExecutionEngine::state;
  using ExecutionEngine::reset;

  void cancelPending(uint32_t now) {
    if (state.state != ExecutionState::WaitConfirm) return;
    state.state = ExecutionState::Failed;
    state.resultMs = state.lastAttemptMs = now;
    if (state.failures != UINT32_MAX) ++state.failures;
  }

  Action service(uint32_t now, bool profileAvailable, const SafetyInputs &in,
                 const Config &cfg, const Decision &decision,
                 const TemplateObserver &templates, Protocol required = Protocol::Auto) {
    if (!cfg.enabled || !profileAvailable || !configValid(cfg)) {
      cancelPending(now);
      return cfg.enabled ? Action{Deny::ProfileUnavailable} : Action{};
    }
    Config strict = cfg;
    strict.brakeBypass = false;
    if (!strict.shiftLimit) strict.shiftLimit = 1;
    Decision gated = decision;
    gated.scrollAuthorized = gated.pressAuthorized = false;
    if (state.state == ExecutionState::WaitConfirm) {
      // Let upstream process confirmation, a new press or timeout first.
      if (in.gear != static_cast<int>(state.target) && in.brakeEpoch == state.brakeEpoch &&
          uint32_t(now-state.sentMs) < kConfirmTimeoutMs) {
        Decision held;
        held.authorizeDuringBrakeHold = true;
        const Deny guard = safetyDeny(in, strict, held);
        const bool fresh = state.lastCanId == 0x229 ? templateReady(templates.v12, now) :
            state.lastCanId == 0x678 && templateReady(templates.v13V14, now);
        if (guard != Deny::NoCandidate || in.gear != state.fromGear || !fresh ||
            (state.fromGear == 1 && in.brakeLamp != 1)) {
          cancelPending(now);
          return {guard != Deny::NoCandidate ? guard : !fresh ? Deny::TemplateStale : Deny::BrakeInvalid};
        }
      }
    } else if (decision.valid && decision.target != Target::None) {
      if (decision.pressAuthorized && (in.speedCentiKph>10 || in.speedCentiKph< -10))
        return {Deny::Moving};
      if (in.gear == 1 && in.brakeLamp != 1) return {Deny::BrakeInvalid};
    }
    return ExecutionEngine::service(now, profileAvailable, in, strict, gated, templates, required);
  }
};
} // namespace gearshift
