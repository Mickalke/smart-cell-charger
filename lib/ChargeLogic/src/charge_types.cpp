#include "charge_types.h"

namespace charge {

const char* to_string(SlotState s) {
  switch (s) {
    case SlotState::Unknown: return "unknown";
    case SlotState::Empty: return "empty";
    case SlotState::Idle: return "idle";
    case SlotState::Precharge: return "precharge";
    case SlotState::CC: return "cc";
    case SlotState::CV: return "cv";
    case SlotState::Full: return "full";
    case SlotState::Error: return "error";
  }
  return "?";
}

const char* to_string(ErrorCode e) {
  switch (e) {
    case ErrorCode::None: return "none";
    case ErrorCode::OverVoltage: return "over_voltage";
    case ErrorCode::OverCurrent: return "over_current";
    case ErrorCode::ChargeTimeout: return "charge_timeout";
    case ErrorCode::PrechargeTimeout: return "precharge_timeout";
  }
  return "?";
}

}  // namespace charge
