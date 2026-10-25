#pragma once

#include <cstdint>

namespace charge {

constexpr int kSlotCount = 8;

// Stan gniazda. Precharge..Error to stany z opisu projektu; Unknown i Idle
// są potrzebne, bo sam pomiar V/I nie zawsze mówi, czy ogniwo jest w gnieździe.
enum class SlotState : uint8_t {
  Unknown,    // nie wiadomo, czy jest ogniwo (start, nagły zanik prądu)
  Empty,      // brak ogniwa (potwierdzone przy wyłączonym zasilaniu)
  Idle,       // ogniwo jest, zasilanie ładowarek wyłączone
  Precharge,  // ładowanie wstępne: V < 2,9 V, prąd ok. I_set / 10
  CC,         // stały prąd
  CV,         // stałe napięcie 4,2 V, prąd maleje
  Full,       // TP4056 zakończył ładowanie
  Error,      // błąd, szczegóły w ErrorCode
};

enum class ErrorCode : uint8_t {
  None,
  OverVoltage,       // V > 4,25 V dłużej niż overvoltage_hold_s
  OverCurrent,       // prąd większy niż daje TP4056: awaria modułu albo pomiaru
  ChargeTimeout,     // przekroczony limit czasu ładowania
  PrechargeTimeout,  // ogniwo nie wychodzi z ładowania wstępnego (uszkodzone)
};

// Jedna próbka gniazda po filtrze FIR, dostarcza ją zadanie pomiarowe.
struct SlotSample {
  float voltage_v = 0;  // napięcie ogniwa, już przeliczone z dzielnika 1:2
  float current_a = 0;  // prąd ładowania, patrz prog_voltage_to_current()
  bool valid = false;   // false = próbka odrzucona albo filtr jeszcze się ustala
};

// Ramka pomiarowa wszystkich gniazd, wysyłana co ok. 1 s.
struct MeasurementFrame {
  uint32_t timestamp_ms = 0;
  // false = przekaźnik rozwarty: w gnieździe z ogniwem napięcie jest wtedy
  // napięciem spoczynkowym, w pustym spada do ~0 V.
  bool chargers_powered = true;
  SlotSample slot[kSlotCount];
};

// Wynik dla jednego gniazda, do WWW i MQTT.
struct SlotStatus {
  SlotState state = SlotState::Unknown;
  ErrorCode error = ErrorCode::None;
  float voltage_v = 0;
  float current_a = 0;
  uint32_t charge_time_s = 0;      // czas ładowania w bieżącej sesji
  int32_t time_to_full_s = -1;     // -1 = nie da się oszacować
  float charged_mah = 0;           // ładunek wprowadzony w bieżącej sesji
  float soc_percent = -1;          // stan naładowania, -1 = nieznany
  float capacity_mah = 0;          // szacowana pojemność, 0 = nieznana
  bool capacity_reliable = false;  // true, gdy ładowanie zaczęło się od prawie pustego ogniwa
  uint32_t completed_charges = 0;  // zakończone ładowania w tym gnieździe
  float equivalent_cycles = 0;     // suma ładunku / pojemność
};

struct ChargerSummary {
  uint8_t cells_present = 0;
  uint8_t cells_charging = 0;
  bool alarm = false;                   // któreś gniazdo w stanie Error
  bool request_power_cut = false;       // prośba do logiki przekaźnika
  bool request_presence_probe = false;  // prośba o krótkie wyłączenie zasilania
  SlotStatus slot[kSlotCount];
};

// Liczniki gniazda zapisywane w NVS, żeby przetrwały restart.
struct SlotCounters {
  uint32_t completed_charges = 0;
  float total_charged_mah = 0;
  float equivalent_cycles = 0;
};

const char* to_string(SlotState s);
const char* to_string(ErrorCode e);

}  // namespace charge
