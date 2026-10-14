#include "comm_task.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "charge_task.h"
#include "relay.h"

namespace {

constexpr uint32_t kPeriodMs = 100;
constexpr uint32_t kPrintEveryMs = 5000;

void print_summary(const charge::ChargerSummary& s) {
  Serial.printf("\nogniwa: %d, ładuje: %d, alarm: %s, przekaźnik: %s\n", s.cells_present, s.cells_charging,
                s.alarm ? "TAK" : "nie", relay_chargers_powered() ? "zwarty" : "rozwarty");
  for (int i = 0; i < charge::kSlotCount; ++i) {
    const charge::SlotStatus& st = s.slot[i];
    Serial.printf("  %d  %-9s %-17s %.3f V  %.3f A  SoC %5.1f%%  %6.0f mAh  %6us  do pełna %6lds\n", i + 1,
                  charge::to_string(st.state), charge::to_string(st.error), st.voltage_v, st.current_a,
                  st.soc_percent, st.charged_mah, static_cast<unsigned>(st.charge_time_s),
                  static_cast<long>(st.time_to_full_s));
  }
}

// Polecenia z portu szeregowego do testów, zanim powstanie strona WWW:
// "off" / "on" – wyłączenie i włączenie ładowania, "reset N" – skasowanie błędu w gnieździe N (1–8).
void handle_command(String line) {
  line.trim();
  if (line == "off") relay_set_user_off(true);
  else if (line == "on") relay_set_user_off(false);
  else if (line.startsWith("reset ")) charge_request_error_reset(line.substring(6).toInt() - 1);
}

// TODO: strona WWW: dane 8 gniazd na żywo, wyłączenie ładowania, kasowanie błędu.
// TODO: MQTT: wysyłanie wyników na serwer.
// Dane: charge_get_summary(); polecenia: relay_set_user_off(), charge_request_error_reset().
void comm_task(void*) {
  uint32_t last_print = 0;
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kPeriodMs));
    if (Serial.available()) handle_command(Serial.readStringUntil('\n'));

    const uint32_t now = millis();
    if (now - last_print >= kPrintEveryMs) {
      last_print = now;
      print_summary(charge_get_summary());
    }
  }
}

}  // namespace

void comm_task_start() { xTaskCreate(comm_task, "comm", 6144, nullptr, 1, nullptr); }
