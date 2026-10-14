#pragma once

#include "charge_config.h"

namespace charge {

// SoC [%] z napięcia spoczynkowego (OCV) dla typowego ogniwa Li-ion NMC 18650.
float soc_from_ocv(float ocv_v);

// Napięcie spoczynkowe z napięcia pod prądem: V - I * R.
float estimate_ocv(float voltage_v, float current_a, const ChargeConfig& cfg);

// SoC w CV: liniowo od SoC na początku spadku prądu do 100 % przy prądzie końcowym.
// Przy wykładniczym zaniku prądu pozostały ładunek jest proporcjonalny do I - I_term.
float soc_in_cv(float soc_at_decay_start, float current_a, float current_at_decay_start,
                const ChargeConfig& cfg);

// Prąd w CV maleje w przybliżeniu jak I(t) = I0 * exp(-t / tau).
// Zwraca tau z dwóch punktów albo wartość domyślną, gdy prąd jeszcze mało spadł.
float estimate_cv_tau(float current_at_decay_start, float current_a, float seconds_decaying,
                      const ChargeConfig& cfg);

// Czas do końca CV: t = tau * ln(I / I_term).
float cv_time_to_full_s(float current_a, float tau_s, const ChargeConfig& cfg);

// Pojemność z ładunku wprowadzonego między soc_start a soc_now, 0 = za mały zakres.
float capacity_from_charge(float charged_mah, float soc_start, float soc_now);

}  // namespace charge
