#include "measurement_task.h"

#include <Arduino.h>
#include <freertos/task.h>

#include "adc_dsp.h"
#include "pins.h"
#include "raw_frame.h"
#include "relay.h"

namespace {

// Co 200 ms następny kanał multipleksera, więc pełny cykl 16 kanałów trwa 3,2 s.
constexpr uint32_t kChannelPeriodMs = 200;
constexpr uint32_t kPublishPeriodMs = 1000;
constexpr uint32_t kMuxSettleMs = 50;  // odczekanie po przełączeniu kanału
constexpr int kMaxSubscribers = 4;

QueueHandle_t g_subscribers[kMaxSubscribers] = {};
int g_subscriber_count = 0;
RawFrame g_frame;  // bufor zbierania; kolejki dostają jego kopie

void select_channel(int ch) {
  for (int bit = 0; bit < 4; ++bit) {
    digitalWrite(kMuxSelectPins[bit], ((ch >> bit) & 1) ? HIGH : LOW);
  }
}

void measurement_task(void*) {
  uint32_t last_publish_ms = millis();
  TickType_t last_wake = xTaskGetTickCount();

  for (int ch = 0;; ch = (ch + 1) % kRawChannels) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kChannelPeriodMs));

    // Okno kanału: przełączenie, odczekanie, seria odczytów one-shot (direct read).
    g_frame.channel_ms[ch] = millis();
    select_channel(ch);
    vTaskDelay(pdMS_TO_TICKS(kMuxSettleMs));
    for (int n = 0; n < kRawSamples; ++n) g_frame.samples[ch][n] = analogRead(kMuxSigPin);
    g_frame.measured[ch] = true;

    const uint32_t now = millis();
    if (now - last_publish_ms < kPublishPeriodMs) continue;
    last_publish_ms = now;

    g_frame.timestamp_ms = now;
    g_frame.chargers_powered = relay_chargers_powered();
    g_frame.relay_change_ms = relay_last_change_ms();
    for (int i = 0; i < g_subscriber_count; ++i) xQueueOverwrite(g_subscribers[i], &g_frame);
  }
}

}  // namespace

void measurement_task_start(const QueueHandle_t* subscribers, int count) {
  for (int i = 0; i < count && i < kMaxSubscribers; ++i) {
    if (subscribers[i] != nullptr) g_subscribers[g_subscriber_count++] = subscribers[i];
  }
  for (uint8_t pin : kMuxSelectPins) pinMode(pin, OUTPUT);
  pinMode(kMuxSigPin, INPUT);
  // Pełne 12 bitów, tłumienie tylko na pinie pomiarowym (kalibracja: adc_dsp_init()).
  analogReadResolution(12);
  analogSetPinAttenuation(kMuxSigPin, static_cast<adc_attenuation_t>(kAdcAtten));

  // Priorytet poniżej Wi-Fi, żeby seria odczytów nie blokowała stosu sieciowego.
  xTaskCreate(measurement_task, "measure", 3072, nullptr, 4, nullptr);
}
