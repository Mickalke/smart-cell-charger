#include "measurement_task.h"

#include <Arduino.h>
#include <esp_adc_cal.h>
#include <freertos/task.h>

#include <cmath>

#include "charge_config.h"
#include "charge_types.h"
#include "pins.h"
#include "relay.h"

// Odczyt ADC i filtr FIR przeniesione z prototypu prototypes/adc-fir-ota:
// seria odczytów one-shot na kanał, dolnoprzepustowy FIR (okienkowany sinc, okno
// Hamminga) i przeliczenie na mV z kalibracją z eFuse. Wynik idzie do logiki ładowania
// jako charge::MeasurementFrame (napięcie w V po dzielniku, prąd w A z pinu PROG).

namespace {

constexpr int kChannels = 16;
// Co 200 ms następny kanał multipleksera, więc pełny cykl 16 kanałów trwa 3,2 s.
constexpr uint32_t kChannelPeriodMs = 200;
constexpr uint32_t kFramePeriodMs = 1000;
constexpr uint32_t kMuxSettleMs = 50;  // odczekanie po przełączeniu kanału

// Seria próbek na kanał i filtr liczony na całej serii (jak w prototypie).
// TODO: sprawdzić na sprzęcie, czy seria mieści się w oknie 200 ms razem z kMuxSettleMs.
constexpr int kSamplesPerChannel = 5010;
constexpr int kFirTaps = kSamplesPerChannel;  // nieparzysta, <= kSamplesPerChannel
constexpr float kFirCutoff = 0.02f;           // ułamek częstotliwości próbkowania (0–0,5)

constexpr adc_atten_t kAdcAtten = ADC_ATTEN_DB_12;
constexpr float kDividerRatio = 2.0f;  // dzielnik 1:2 na napięciu ogniwa

QueueHandle_t g_mailbox = nullptr;
const charge::ChargeConfig kChargeCfg{};
esp_adc_cal_characteristics_t g_adc_cal;

// Bufor tylko na jeden kanał: każdy kanał jest filtrowany od razu po swojej serii.
uint16_t g_samples[kSamplesPerChannel];
float g_fir_coeffs[kFirTaps];

// Współczynniki FIR metodą okienkowanego sinc, wzmocnienie dla składowej stałej = 1.
void fir_init() {
  const int mid = (kFirTaps - 1) / 2;
  float sum = 0;
  for (int i = 0; i < kFirTaps; ++i) {
    const int m = i - mid;
    const float h = (m == 0) ? 2.0f * kFirCutoff : std::sin(2.0f * PI * kFirCutoff * m) / (PI * m);
    const float window = 0.54f - 0.46f * std::cos(2.0f * PI * i / (kFirTaps - 1));
    g_fir_coeffs[i] = h * window;
    sum += g_fir_coeffs[i];
  }
  for (float& c : g_fir_coeffs) c /= sum;
}

// Przefiltrowana (ułamkowa) wartość surowa → mV z kalibracją eFuse. Interpolacja między
// sąsiednimi kodami ADC zachowuje rozdzielczość uzyskaną z filtracji.
float raw_to_mv(float raw) {
  if (raw < 0) raw = 0;
  if (raw > 4095) raw = 4095;
  const uint32_t lo = static_cast<uint32_t>(raw);
  const uint32_t hi = lo < 4095 ? lo + 1 : lo;
  const float mv_lo = esp_adc_cal_raw_to_voltage(lo, &g_adc_cal);
  const float mv_hi = esp_adc_cal_raw_to_voltage(hi, &g_adc_cal);
  return mv_lo + (raw - lo) * (mv_hi - mv_lo);
}

void select_channel(int ch) {
  for (int bit = 0; bit < 4; ++bit) {
    digitalWrite(kMuxSelectPins[bit], ((ch >> bit) & 1) ? HIGH : LOW);
  }
}

// Okno kanału: przełączenie multipleksera, odczekanie na ustalenie sygnału, seria
// odczytów one-shot (direct read) i filtr FIR na tej serii. Zwraca napięcie w V.
float measure_channel(int ch) {
  select_channel(ch);
  vTaskDelay(pdMS_TO_TICKS(kMuxSettleMs));
  for (int n = 0; n < kSamplesPerChannel; ++n) g_samples[n] = analogRead(kMuxSigPin);

  // Wyjście filtru dla ostatniej próbki serii (splot z ostatnimi kFirTaps próbkami).
  float y = 0;
  for (int i = 0; i < kFirTaps; ++i) y += g_fir_coeffs[i] * g_samples[kSamplesPerChannel - 1 - i];
  return raw_to_mv(y) / 1000.0f;
}

// TODO: odrzucanie wadliwych próbek (np. nagłe skoki, odczyt na granicy zakresu ADC).
bool sample_ok(float voltage_v, float current_a) {
  (void)voltage_v;
  (void)current_a;
  return true;
}

void measurement_task(void*) {
  float channel_v[kChannels] = {};
  uint32_t measured_ms[kChannels] = {};
  bool measured[kChannels] = {};
  uint32_t last_frame_ms = millis();
  TickType_t last_wake = xTaskGetTickCount();

  for (int ch = 0;; ch = (ch + 1) % kChannels) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kChannelPeriodMs));
    measured_ms[ch] = millis();
    channel_v[ch] = measure_channel(ch);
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
      out.voltage_v = channel_v[kVoltageChannel[s]] * kDividerRatio;
      out.current_a = charge::prog_voltage_to_current(channel_v[kCurrentChannel[s]], kChargeCfg);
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
  pinMode(kMuxSigPin, INPUT);

  // Pełne 12 bitów, tłumienie tylko na pinie pomiarowym, kalibracja fabryczna z eFuse.
  analogReadResolution(12);
  analogSetPinAttenuation(kMuxSigPin, static_cast<adc_attenuation_t>(kAdcAtten));
  esp_adc_cal_characterize(ADC_UNIT_1, kAdcAtten, ADC_WIDTH_BIT_12, 1100, &g_adc_cal);
  fir_init();

  // Priorytet poniżej Wi-Fi: seria 5010 odczytów nie może blokować stosu sieciowego.
  xTaskCreate(measurement_task, "measure", 4096, nullptr, 4, nullptr);
}
