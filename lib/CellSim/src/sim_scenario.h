#pragma once

#include <cstdint>

#include "cell_sim.h"
#include "charge_types.h"

// Scenariusz trybu symulacji: 8 gniazd w różnych stanach, po 20 min wyjęcie
// ogniwa z gniazda 3, po 30 min włożenie ogniwa do gniazda 5 (czas symulacji).
class SimScenario {
 public:
  SimScenario();

  // Przesuwa symulację o `seconds` sekund i wypełnia ramkę pomiarową.
  void advance(uint32_t seconds, bool powered, charge::MeasurementFrame& frame);
  uint32_t time_s() const { return time_s_; }

 private:
  void apply_events();

  CellSim cells_[charge::kSlotCount];
  uint32_t time_s_ = 0;
};
