#pragma once

#include <cstdint>

#include "charge_config.h"
#include "charge_types.h"

namespace charge {

// Logika jednego gniazda: stan ładowania, bieżąca sesja i liczniki.
// Nie zależy od sprzętu, więc da się ją testować na komputerze.
class SlotTracker {
 public:
  explicit SlotTracker(const ChargeConfig& cfg = ChargeConfig());

  // Nowa próbka po filtrze FIR, wywoływane co ok. 1 s.
  void update(const SlotSample& sample, uint32_t now_ms, bool powered);

  // Polecenie z WWW: skasowanie błędu i ponowna ocena gniazda.
  void reset_error();

  SlotStatus status() const;
  SlotState state() const { return state_; }
  bool cell_present() const;
  bool charging() const;
  bool powered() const { return powered_; }

  SlotCounters counters() const { return counters_; }
  void set_counters(const SlotCounters& c) { counters_ = c; }
  void set_config(const ChargeConfig& cfg) { cfg_ = cfg; }

 private:
  // Sesja = jedno włożone ogniwo, od początku ładowania do wyjęcia.
  struct Session {
    bool active = false;
    bool completed = false;
    float charged_mah = 0;
    float charge_time_s = 0;
    float precharge_time_s = 0;
    float soc_start = 0;
    float soc = 0;
    float last_ocv_v = 0;
    float capacity_mah = 0;
    bool capacity_reliable = false;
    // Faza CV: prąd najpierw trzyma się I_set, potem maleje wykładniczo.
    float cv_peak_current_a = 0;
    float decay_start_current_a = 0;
    float soc_at_decay_start = 0;
    float decay_s = 0;
    int32_t time_to_full_s = -1;
  };

  void update_powered(float dt_s);
  void update_unpowered();
  void track_current_drop(bool flowing, float dt_s);
  void check_errors(float dt_s);
  void update_phase();
  void begin_charging();
  void start_session(float ocv_v);
  void mark_full();
  void accumulate_charge(float dt_s);
  void update_estimates(float dt_s);
  int32_t estimate_time_to_full(bool decaying) const;
  void raise_error(ErrorCode e);

  ChargeConfig cfg_;
  SlotState state_ = SlotState::Unknown;
  ErrorCode error_ = ErrorCode::None;
  Session session_;
  SlotCounters counters_;

  bool has_sample_ = false;
  bool powered_ = true;
  uint32_t last_sample_ms_ = 0;
  float voltage_v_ = 0;
  float current_a_ = 0;
  float idle_soc_ = -1;  // SoC z napięcia spoczynkowego w stanie Idle

  // Zanik prądu: koniec ładowania albo wyjęcie ogniwa.
  static constexpr int kRecent = 4;
  float recent_current_[kRecent] = {};
  int recent_pos_ = 0;
  bool in_drop_ = false;
  float zero_current_s_ = 0;
  float current_before_drop_ = 0;

  float over_voltage_s_ = 0;
  float over_current_s_ = 0;
};

}  // namespace charge
