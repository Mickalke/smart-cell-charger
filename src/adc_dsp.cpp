#include "adc_dsp.h"

#include <Arduino.h>

#include <cmath>

namespace {

constexpr int kFirTaps = 41;         // rząd 40, nieparzysta liczba współczynników
constexpr float kFirCutoff = 0.02f;  // TODO: dobór współczynników; ułamek częstotliwości próbkowania

float g_fir_coeffs[kFirTaps];
esp_adc_cal_characteristics_t g_adc_cal;

}  // namespace

void adc_dsp_init() {
  esp_adc_cal_characterize(ADC_UNIT_1, kAdcAtten, ADC_WIDTH_BIT_12, 1100, &g_adc_cal);

  // Okienkowany sinc z oknem Hamminga, wzmocnienie dla składowej stałej = 1.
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

float adc_fir(const uint16_t* samples, int count) {
  if (count < kFirTaps) return count > 0 ? samples[count - 1] : 0.0f;
  float y = 0;
  for (int i = 0; i < kFirTaps; ++i) y += g_fir_coeffs[i] * samples[count - 1 - i];
  return y;
}

// Interpolacja między sąsiednimi kodami ADC zachowuje rozdzielczość uzyskaną z filtracji.
float adc_raw_to_mv(float raw) {
  if (raw < 0) raw = 0;
  if (raw > 4095) raw = 4095;
  const uint32_t lo = static_cast<uint32_t>(raw);
  const uint32_t hi = lo < 4095 ? lo + 1 : lo;
  const float mv_lo = esp_adc_cal_raw_to_voltage(lo, &g_adc_cal);
  const float mv_hi = esp_adc_cal_raw_to_voltage(hi, &g_adc_cal);
  return mv_lo + (raw - lo) * (mv_hi - mv_lo);
}

float adc_channel_mv(const RawFrame& frame, int ch) {
  return adc_raw_to_mv(adc_fir(frame.samples[ch], kRawSamples));
}
