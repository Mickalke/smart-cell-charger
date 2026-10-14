#include "soc_estimator.h"

#include <cmath>

namespace charge {

namespace {

struct OcvPoint {
  float v;
  float soc;
};

// Typowa krzywa OCV ogniwa NMC w spoczynku; warto ją podmienić po pomiarach własnych ogniw.
const OcvPoint kOcvTable[] = {
    {3.00f, 0.0f},  {3.30f, 5.0f},  {3.45f, 10.0f}, {3.55f, 20.0f}, {3.62f, 30.0f},
    {3.68f, 40.0f}, {3.74f, 50.0f}, {3.80f, 60.0f}, {3.88f, 70.0f}, {3.96f, 80.0f},
    {4.06f, 90.0f}, {4.15f, 97.0f}, {4.20f, 100.0f},
};
const int kOcvPoints = sizeof(kOcvTable) / sizeof(kOcvTable[0]);

// Poniżej tego zakresu SoC wynik pojemności jest za bardzo zgadywany.
const float kMinSocSpanForCapacity = 20.0f;

}  // namespace

float soc_from_ocv(float ocv_v) {
  if (ocv_v <= kOcvTable[0].v) return kOcvTable[0].soc;
  for (int i = 1; i < kOcvPoints; ++i) {
    if (ocv_v < kOcvTable[i].v) {
      const OcvPoint& a = kOcvTable[i - 1];
      const OcvPoint& b = kOcvTable[i];
      return a.soc + (ocv_v - a.v) / (b.v - a.v) * (b.soc - a.soc);
    }
  }
  return 100.0f;
}

float estimate_ocv(float voltage_v, float current_a, const ChargeConfig& cfg) {
  return voltage_v - current_a * cfg.internal_resistance_ohm;
}

float soc_in_cv(float soc_at_decay_start, float current_a, float current_at_decay_start,
                const ChargeConfig& cfg) {
  const float span = current_at_decay_start - cfg.termination_current_a;
  if (span <= 0.0f) return 100.0f;
  float done = (current_at_decay_start - current_a) / span;
  if (done < 0.0f) done = 0.0f;
  if (done > 1.0f) done = 1.0f;
  return soc_at_decay_start + (100.0f - soc_at_decay_start) * done;
}

float estimate_cv_tau(float current_at_decay_start, float current_a, float seconds_decaying,
                      const ChargeConfig& cfg) {
  if (current_a <= 0.0f || seconds_decaying < 60.0f) return cfg.cv_tau_default_s;
  const float ratio = current_at_decay_start / current_a;
  if (ratio < 1.2f) return cfg.cv_tau_default_s;
  return seconds_decaying / std::log(ratio);
}

float cv_time_to_full_s(float current_a, float tau_s, const ChargeConfig& cfg) {
  if (current_a <= cfg.termination_current_a) return 0.0f;
  return tau_s * std::log(current_a / cfg.termination_current_a);
}

float capacity_from_charge(float charged_mah, float soc_start, float soc_now) {
  const float span = soc_now - soc_start;
  if (span < kMinSocSpanForCapacity) return 0.0f;
  return charged_mah / (span / 100.0f);
}

}  // namespace charge
