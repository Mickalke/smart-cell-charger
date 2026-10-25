#include "charge_task.h"

#include <Preferences.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>

#include "adc_dsp.h"
#include "charge_manager.h"
#include "pins.h"
#include "raw_frame.h"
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
QueueHandle_t g_raw_queue = nullptr;
RawFrame g_raw;  // kopia z kolejki; statycznie, bo ma ok. 8 KB

constexpr float kVoltageDivider = 2.0f;  // dzielnik 1:2 na napięciu ogniwa

// Surowe próbki → napięcie (V) i prąd (A) każdego gniazda. Gniazdo jest ważne dopiero,
// gdy oba jego kanały zmierzono po ostatnim przełączeniu przekaźnika.
void raw_to_measurement(const RawFrame& raw, charge::MeasurementFrame& out) {
  out.timestamp_ms = raw.timestamp_ms;
  out.chargers_powered = raw.chargers_powered;
  for (int s = 0; s < charge::kSlotCount; ++s) {
    const int vch = kVoltageChannel[s], ich = kCurrentChannel[s];
    charge::SlotSample& slot = out.slot[s];
    slot.voltage_v = adc_channel_mv(raw, vch) / 1000.0f * kVoltageDivider;
    slot.current_a = charge::prog_voltage_to_current(adc_channel_mv(raw, ich) / 1000.0f, g_manager.config());
    slot.valid = raw_channel_fresh(raw, vch) && raw_channel_fresh(raw, ich);
  }
}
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
    if (g_raw_queue != nullptr && xQueueReceive(g_raw_queue, &g_raw, 0) == pdTRUE) {
      raw_to_measurement(g_raw, frame);
      g_manager.update(frame);
    } else if (g_mailbox != nullptr && xQueueReceive(g_mailbox, &frame, 0) == pdTRUE) {
      g_manager.update(frame);
    }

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

void charge_task_start(QueueHandle_t raw_queue, QueueHandle_t measurement_mailbox,
                       const charge::ChargeConfig& cfg) {
  g_manager.set_config(cfg);
  g_raw_queue = raw_queue;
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
