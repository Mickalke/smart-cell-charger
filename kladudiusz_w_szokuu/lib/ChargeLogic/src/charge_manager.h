#pragma once

#include <cstdint>

#include "charge_config.h"
#include "charge_types.h"
#include "slot_tracker.h"

namespace charge {

// Wszystkie gniazda razem: liczba ogniw, alarm i prośby do logiki przekaźnika.
class ChargeManager {
 public:
  explicit ChargeManager(const ChargeConfig& cfg = ChargeConfig());

  void update(const MeasurementFrame& frame);
  ChargerSummary summary() const;

  void reset_error(int slot);
  SlotCounters counters(int slot) const;
  void set_counters(int slot, const SlotCounters& c);
  const ChargeConfig& config() const { return cfg_; }
  void set_config(const ChargeConfig& cfg);

 private:
  ChargeConfig cfg_;
  SlotTracker slots_[kSlotCount];
  uint32_t now_ms_ = 0;
  uint32_t last_probe_ms_ = 0;
  bool probed_ = false;
};

}  // namespace charge
