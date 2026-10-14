#include "charge_task.h"

#include <Preferences.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>

#include "charge_manager.h"
#include "simulated_cells.h"

namespace {

constexpr uint32_t kPeriodMs = 1000;
constexpr uint32_t kSavePeriodS = 600;  // flash ma ograniczoną liczbę zapisów
// Symulacja ma osobne liczniki, żeby nie mieszały się z prawdziwymi ładowaniami.
constexpr const char* kNvsNamespace = SIMULATED_CELLS ? "charge-sim" : "charge";

charge::ChargeManager g_manager;
charge::ChargerSummary g_summary;
SemaphoreHandle_t g_summary_mutex = nullptr;
QueueHandle_t g_mailbox = nullptr;
std::atomic<uint32_t> g_reset_mask{0};

void slot_key(int slot, char* key, size_t len) { snprintf(key, len, "slot%d", slot); }

void load_counters() {
  Preferences prefs;
  prefs.begin(kNvsNamespace, true);
  for (int i = 0; i < charge::kSlotCount; ++i) {
    char key[8];
    slot_key(i, key, sizeof(key));
    charge::SlotCounters c;
    if (prefs.getBytes(key, &c, sizeof(c)) == sizeof(c)) g_manager.set_counters(i, c);
  }
  prefs.end();
}

void save_counters() {
  Preferences prefs;
  prefs.begin(kNvsNamespace, false);
  for (int i = 0; i < charge::kSlotCount; ++i) {
    char key[8];
    slot_key(i, key, sizeof(key));
    const charge::SlotCounters c = g_manager.counters(i);
    prefs.putBytes(key, &c, sizeof(c));
  }
  prefs.end();
}

uint32_t total_completed() {
  uint32_t n = 0;
  for (int i = 0; i < charge::kSlotCount; ++i) n += g_manager.counters(i).completed_charges;
  return n;
}

void charge_task(void*) {
  load_counters();
  uint32_t saved_completed = total_completed();
  uint32_t seconds_since_save = 0;
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kPeriodMs));

    const uint32_t resets = g_reset_mask.exchange(0);
    for (int i = 0; i < charge::kSlotCount; ++i) {
      if (resets & (1u << i)) g_manager.reset_error(i);
    }

    charge::MeasurementFrame frame;
    if (xQueueReceive(g_mailbox, &frame, 0) == pdTRUE) g_manager.update(frame);

    const charge::ChargerSummary summary = g_manager.summary();
    xSemaphoreTake(g_summary_mutex, portMAX_DELAY);
    g_summary = summary;
    xSemaphoreGive(g_summary_mutex);

    // Zapis po każdym zakończonym ładowaniu, a ładunek i cykle co 10 min.
    const uint32_t completed = total_completed();
    if (completed != saved_completed || ++seconds_since_save >= kSavePeriodS) {
      save_counters();
      saved_completed = completed;
      seconds_since_save = 0;
    }
  }
}

}  // namespace

void charge_task_start(QueueHandle_t measurement_mailbox, const charge::ChargeConfig& cfg) {
  g_manager.set_config(cfg);
  g_mailbox = measurement_mailbox;
  g_summary_mutex = xSemaphoreCreateMutex();
  xTaskCreate(charge_task, "charge", 4096, nullptr, 2, nullptr);
}

charge::ChargerSummary charge_get_summary() {
  charge::ChargerSummary copy;
  if (g_summary_mutex == nullptr) return copy;
  xSemaphoreTake(g_summary_mutex, portMAX_DELAY);
  copy = g_summary;
  xSemaphoreGive(g_summary_mutex);
  return copy;
}

void charge_request_error_reset(int slot) {
  if (slot >= 0 && slot < charge::kSlotCount) g_reset_mask.fetch_or(1u << slot);
}
