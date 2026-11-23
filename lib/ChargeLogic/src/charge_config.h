#pragma once

#include <cstdint>

namespace charge {

// Progi dla modułu TP4056 z R_PROG = 1,2 kΩ (I_set = 1 A), wartości z noty TP4056.
// Progi wykrywania obecności ogniwa trzeba sprawdzić na prawdziwym module.
struct ChargeConfig {
  float r_prog_ohm = 1200.0f;

  // Fazy ładowania
  float precharge_voltage_v = 2.9f;    // poniżej TP4056 ładuje prądem I_set / 10
  float cv_entry_voltage_v = 4.15f;
  float state_hysteresis_v = 0.05f;
  float termination_current_a = 0.1f;  // TP4056 kończy przy I_set / 10

  // Obecność ogniwa
  float presence_current_a = 0.03f;      // płynie prąd = ogniwo na pewno jest
  float probe_present_voltage_v = 2.0f;  // zasilanie wyłączone: wyższe napięcie = ogniwo jest
  float new_cell_ocv_v = 4.0f;           // prąd w stanie Full przy niższym OCV = nowe ogniwo
  float resume_max_ocv_diff_v = 0.1f;    // po chwilowym zaniku prądu nadal to samo ogniwo
  uint32_t zero_current_confirm_s = 3;
  uint32_t idle_to_full_s = 10;
  uint32_t probe_interval_s = 300;

  // Zabezpieczenia
  float overvoltage_v = 4.25f;
  uint32_t overvoltage_hold_s = 3;
  float overcurrent_a = 1.3f;
  uint32_t overcurrent_hold_s = 3;
  uint32_t max_charge_time_s = 6 * 3600;
  uint32_t max_precharge_time_s = 30 * 60;

  // Estymacja
  float internal_resistance_ohm = 0.15f;  // ogniwo + gniazdo, do napięcia spoczynkowego
  float nominal_capacity_mah = 2500.0f;   // dopóki pojemność nie jest znana
  float cv_entry_soc_percent = 85.0f;     // typowy SoC, gdy prąd w CV zaczyna spadać
  float cv_tau_default_s = 1200.0f;       // stała czasowa zaniku prądu w CV przed jej pomiarem
  float reliable_start_soc_percent = 20.0f;
  uint32_t max_sample_gap_s = 5;          // dłuższa przerwa w danych = nie całkujemy prądu
};

// TP4056: I_BAT = V_PROG / R_PROG * 1200
inline float prog_voltage_to_current(float v_prog, const ChargeConfig& cfg) {
  return v_prog / cfg.r_prog_ohm * 1200.0f;
}

}  // namespace charge
