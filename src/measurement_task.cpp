#include "measurement_task.h"

#include <Arduino.h>
#include <freertos/task.h>

#include "charge_config.h"
#include "charge_types.h"
#include "pins.h"
#include "relay.h"

namespace {

constexpr int kChannels = 16;
constexpr uint32_t kSamplePeriodMs = 10;  // TODO: dobrać; teraz 100 próbek/s na kanał
constexpr uint32_t kFramePeriodMs = 1000;
constexpr uint32_t kMuxSettleUs = 50;     // TODO: sprawdzić czas ustalenia po zmianie kanału
constexpr int kFirTaps = 41;              // filtr rzędu 40
// Po starcie i po przełączeniu przekaźnika filtr potrzebuje pełnego okna nowych próbek.
constexpr uint32_t kFirSettleMs = kFirTaps * kSamplePeriodMs;

QueueHandle_t g_mailbox = nullptr;
const charge::ChargeConfig kChargeCfg{};

void select_channel(int ch) {
  for (int bit = 0; bit < 4; ++bit) {
    digitalWrite(kMuxSelectPins[bit], ((ch >> bit) & 1) ? HIGH : LOW);
  }
}

float read_channel_v(int ch) {
  select_channel(ch);
  delayMicroseconds(kMuxSettleUs);
  return analogReadMilliVolts(kMuxSigPin) / 1000.0f;
}

// TODO: filtr FIR rzędu 40, osobno dla każdego kanału (współczynniki i implementacja).
// Na razie przepuszcza próbkę bez zmian.
float fir_filter(int ch, float sample_v) {
  (void)ch;
  return sample_v;
}

// TODO: odrzucanie wadliwych próbek (np. nagłe skoki, odczyt na granicy zakresu ADC).
bool sample_ok(float voltage_v, float current_a) {
  (void)voltage_v;
  (void)current_a;
  return true;
}

void measurement_task(void*) {
  float filtered_v[kChannels] = {};
  uint32_t last_frame_ms = millis();
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kSamplePeriodMs));
    for (int ch = 0; ch < kChannels; ++ch) filtered_v[ch] = fir_filter(ch, read_channel_v(ch));

    const uint32_t now = millis();
    if (now - last_frame_ms < kFramePeriodMs) continue;
    last_frame_ms = now;

    charge::MeasurementFrame frame;
    frame.timestamp_ms = now;
    frame.chargers_powered = relay_chargers_powered();
    const bool settling = now - relay_last_change_ms() < kFirSettleMs;
    for (int s = 0; s < charge::kSlotCount; ++s) {
      charge::SlotSample& out = frame.slot[s];
      out.voltage_v = filtered_v[kVoltageChannel[s]] * 2.0f;  // dzielnik 1:2
      out.current_a = charge::prog_voltage_to_current(filtered_v[kCurrentChannel[s]], kChargeCfg);
      out.valid = !settling && sample_ok(out.voltage_v, out.current_a);
    }
    xQueueOverwrite(g_mailbox, &frame);
  }
}

}  // namespace

void measurement_task_start(QueueHandle_t measurement_mailbox) {
  g_mailbox = measurement_mailbox;
  for (uint8_t pin : kMuxSelectPins) pinMode(pin, OUTPUT);
  // Domyślne tłumienie ADC (11 dB) mierzy do ok. 2,5 V; dzielnik daje najwyżej 2,1 V.
  xTaskCreate(measurement_task, "measure", 4096, nullptr, 4, nullptr);
}
