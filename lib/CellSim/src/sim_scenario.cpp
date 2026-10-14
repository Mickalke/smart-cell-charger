#include "sim_scenario.h"

namespace {
const uint32_t kRemoveAt_s = 20 * 60;
const uint32_t kInsertAt_s = 30 * 60;
}  // namespace

SimScenario::SimScenario() {
  // Gniazda 1–8: CC od prawie pustego, kończy CV, CC, ładowanie wstępne,
  // puste, pełne (bez prądu), CC, puste.
  const float soc[charge::kSlotCount] = {0.05f, 0.995f, 0.40f, 0.008f, 0.0f, 0.999f, 0.65f, 0.0f};
  const bool present[charge::kSlotCount] = {true, true, true, true, false, true, true, false};
  for (int i = 0; i < charge::kSlotCount; ++i) {
    cells_[i].soc = soc[i];
    cells_[i].present = present[i];
  }
}

void SimScenario::apply_events() {
  if (time_s_ == kRemoveAt_s) cells_[2].present = false;
  if (time_s_ == kInsertAt_s) {
    cells_[4].present = true;
    cells_[4].soc = 0.2f;
    cells_[4].terminated = false;
  }
}

void SimScenario::advance(uint32_t seconds, bool powered, charge::MeasurementFrame& frame) {
  for (uint32_t k = 0; k < seconds; ++k) {
    ++time_s_;
    apply_events();
    for (int i = 0; i < charge::kSlotCount; ++i) {
      cells_[i].step(1.0f, powered, frame.slot[i].voltage_v, frame.slot[i].current_a);
    }
  }
  for (charge::SlotSample& s : frame.slot) s.valid = true;
  frame.timestamp_ms = time_s_ * 1000;
  frame.chargers_powered = powered;
}
