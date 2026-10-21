#include "relay.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>

#include "charge_task.h"
#include "imu_task.h"
#include "pins.h"

namespace {

constexpr uint32_t kPeriodMs = 100;
// Próba obecności: przekaźnik rozwarty na tyle długo, żeby multiplekser zmierzył na nowo
// wszystkie 16 kanałów (3,2 s) i logika ładowania dostała co najmniej jedną ramkę bez zasilania.
constexpr uint32_t kProbeMs = 5000;
constexpr uint32_t kMinProbeGapMs = 10000;

std::atomic<bool> g_powered{false};
std::atomic<uint32_t> g_last_change_ms{0};
std::atomic<bool> g_user_off{false};

void drive(bool on) { digitalWrite(kRelayPin, on == kRelayActiveHigh ? HIGH : LOW); }

void set_power(bool on) {
  if (on == g_powered.load()) return;
  drive(on);
  g_powered = on;
  g_last_change_ms = millis();
}

bool reached(uint32_t now, uint32_t deadline) { return static_cast<int32_t>(now - deadline) >= 0; }

// TODO: logika odłączania zasilania: kolejne powody wyłączenia i decyzja, czy
// wyłączenie ma trzymać do potwierdzenia z WWW.
void relay_task(void*) {
  // Po starcie najpierw próba obecności: ogniwa mierzone bez ładowania.
  bool probing = true;
  uint32_t probe_until = millis() + kProbeMs;
  uint32_t last_probe_end = 0;
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kPeriodMs));
    const uint32_t now = millis();
    const charge::ChargerSummary summary = charge_get_summary();
    const bool must_cut = summary.request_power_cut || imu_tipped() || g_user_off.load();

    if (probing && reached(now, probe_until)) {
      probing = false;
      last_probe_end = now;
    }
    if (!probing && !must_cut && summary.request_presence_probe &&
        now - last_probe_end >= kMinProbeGapMs) {
      probing = true;
      probe_until = now + kProbeMs;
    }
    set_power(!must_cut && !probing);
  }
}

}  // namespace

void relay_init() {
  pinMode(kRelayPin, OUTPUT);
  drive(false);
  g_powered = false;
  g_last_change_ms = millis();
}

void relay_task_start() { xTaskCreate(relay_task, "relay", 3072, nullptr, 5, nullptr); }

bool relay_chargers_powered() { return g_powered.load(); }

uint32_t relay_last_change_ms() { return g_last_change_ms.load(); }

void relay_set_user_off(bool off) { g_user_off = off; }
