#include "measurement_task.h"

#include <Arduino.h>
#include <freertos/task.h>

#include "charge_config.h"
#include "charge_types.h"
#include "pins.h"
#include "relay.h"

namespace {

constexpr int kChannels = 16;
// Co 200 ms następny kanał multipleksera, więc pełny cykl 16 kanałów trwa 3,2 s.
constexpr uint32_t kChannelPeriodMs = 200;
constexpr uint32_t kFramePeriodMs = 1000;
constexpr uint32_t kMuxSettleMs = 50;  // TODO: sprawdzić czas ustalenia po zmianie kanału
constexpr int kFirTaps = 41;           // filtr rzędu 40

QueueHandle_t g_mailbox = nullptr;
const charge::ChargeConfig kChargeCfg{};

// TODO: współczynniki filtru FIR rzędu 40. Na razie średnia z 41 próbek
// (też FIR, ale o słabym tłumieniu poza pasmem).
float g_fir_coeffs[kFirTaps];

void fir_init() {
  for (float& c : g_fir_coeffs) c = 1.0f / kFirTaps;
}

void select_channel(int ch) {
  for (int bit = 0; bit < 4; ++bit) {
    digitalWrite(kMuxSelectPins[bit], ((ch >> bit) & 1) ? HIGH : LOW);
  }
}

// Okno kanału: przełączenie multipleksera, odczekanie na ustalenie sygnału, seria
// odczytów ADC bezpośrednio (direct read, one-shot) i filtr FIR na tej serii.
// Każdy kanał ma osobną serię próbek, więc filtry kanałów się nie mieszają.
float measure_channel(int ch) {
  select_channel(ch);
  vTaskDelay(pdMS_TO_TICKS(kMuxSettleMs));
  float y = 0;
  for (int i = 0; i < kFirTaps; ++i) y += g_fir_coeffs[i] * analogReadMilliVolts(kMuxSigPin);
  return y / 1000.0f;
}

// TODO: odrzucanie wadliwych próbek (np. nagłe skoki, odczyt na granicy zakresu ADC).
bool sample_ok(float voltage_v, float current_a) {
  (void)voltage_v;
  (void)current_a;
  return true;
}

void measurement_task(void*) {
  float filtered_v[kChannels] = {};
  uint32_t measured_ms[kChannels] = {};
  bool measured[kChannels] = {};
  uint32_t last_frame_ms = millis();
  TickType_t last_wake = xTaskGetTickCount();

  for (int ch = 0;; ch = (ch + 1) % kChannels) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kChannelPeriodMs));
    measured_ms[ch] = millis();
    filtered_v[ch] = measure_channel(ch);
    measured[ch] = true;

    const uint32_t now = millis();
    if (now - last_frame_ms < kFramePeriodMs) continue;
    last_frame_ms = now;

    // Kanał zmierzony przed ostatnim przełączeniem przekaźnika nie pasuje do obecnego
    // stanu ładowarek, więc gniazdo czeka, aż oba jego kanały zostaną zmierzone na nowo.
    const uint32_t relay_change_ms = relay_last_change_ms();
    auto fresh = [&](int c) {
      return measured[c] && static_cast<int32_t>(measured_ms[c] - relay_change_ms) >= 0;
    };

    charge::MeasurementFrame frame;
    frame.timestamp_ms = now;
    frame.chargers_powered = relay_chargers_powered();
    for (int s = 0; s < charge::kSlotCount; ++s) {
      charge::SlotSample& out = frame.slot[s];
      out.voltage_v = filtered_v[kVoltageChannel[s]] * 2.0f;  // dzielnik 1:2
      out.current_a = charge::prog_voltage_to_current(filtered_v[kCurrentChannel[s]], kChargeCfg);
      out.valid = fresh(kVoltageChannel[s]) && fresh(kCurrentChannel[s]) &&
                  sample_ok(out.voltage_v, out.current_a);
    }
    xQueueOverwrite(g_mailbox, &frame);
  }
}

}  // namespace

void measurement_task_start(QueueHandle_t measurement_mailbox) {
  g_mailbox = measurement_mailbox;
  for (uint8_t pin : kMuxSelectPins) pinMode(pin, OUTPUT);
  fir_init();
  // Domyślne tłumienie ADC (11 dB) mierzy do ok. 2,5 V; dzielnik daje najwyżej 2,1 V.
  xTaskCreate(measurement_task, "measure", 4096, nullptr, 4, nullptr);
}
