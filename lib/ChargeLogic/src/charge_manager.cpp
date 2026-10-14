#include "charge_manager.h"

namespace charge {

ChargeManager::ChargeManager(const ChargeConfig& cfg) { set_config(cfg); }

void ChargeManager::set_config(const ChargeConfig& cfg) {
  cfg_ = cfg;
  for (SlotTracker& s : slots_) s.set_config(cfg);
}

void ChargeManager::update(const MeasurementFrame& frame) {
  now_ms_ = frame.timestamp_ms;
  if (!frame.chargers_powered) {
    last_probe_ms_ = frame.timestamp_ms;
    probed_ = true;
  }
  for (int i = 0; i < kSlotCount; ++i) {
    slots_[i].update(frame.slot[i], frame.timestamp_ms, frame.chargers_powered);
  }
}

ChargerSummary ChargeManager::summary() const {
  ChargerSummary sum;
  bool any_unknown = false;
  bool any_not_charging = false;  // puste albo pełne gniazdo: tu zmiana może przejść niezauważona

  for (int i = 0; i < kSlotCount; ++i) {
    const SlotTracker& s = slots_[i];
    sum.slot[i] = s.status();
    if (s.cell_present()) sum.cells_present++;
    if (s.charging() && s.powered()) sum.cells_charging++;
    if (s.state() == SlotState::Error) sum.alarm = true;
    if (s.state() == SlotState::Unknown) any_unknown = true;
    if (!s.charging()) any_not_charging = true;
  }

  // Przekaźnik jest jeden, więc błąd w jednym gnieździe wyłącza wszystkie.
  sum.request_power_cut = sum.alarm;
  const bool probe_due = !probed_ || now_ms_ - last_probe_ms_ >= cfg_.probe_interval_s * 1000u;
  sum.request_presence_probe = any_unknown || (any_not_charging && probe_due);
  return sum;
}

void ChargeManager::reset_error(int slot) {
  if (slot >= 0 && slot < kSlotCount) slots_[slot].reset_error();
}

SlotCounters ChargeManager::counters(int slot) const {
  if (slot < 0 || slot >= kSlotCount) return SlotCounters();
  return slots_[slot].counters();
}

void ChargeManager::set_counters(int slot, const SlotCounters& c) {
  if (slot >= 0 && slot < kSlotCount) slots_[slot].set_counters(c);
}

}  // namespace charge
