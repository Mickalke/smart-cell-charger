#pragma once

#include <algorithm>

// Prosty model ogniwa 18650 w gnieździe z TP4056, do testów i trybu symulacji.
// Krzywa OCV i opór celowo różnią się od założeń estymatora.
struct CellSim {
  bool present = false;
  float capacity_mah = 3000.0f;
  float soc = 0.5f;      // 0..1
  float r_ohm = 0.12f;   // opór wewnętrzny + gniazdo (estymator zakłada 0,15 Ω)
  bool terminated = false;

  float ocv() const {
    static const float kSoc[] = {0.00f, 0.02f, 0.05f, 0.10f, 0.20f, 0.30f, 0.40f,
                                 0.50f, 0.60f, 0.70f, 0.80f, 0.90f, 1.00f};
    static const float kV[] = {2.70f, 3.05f, 3.32f, 3.47f, 3.56f, 3.63f, 3.69f,
                               3.75f, 3.82f, 3.90f, 3.98f, 4.07f, 4.19f};
    for (int i = 1; i < 13; ++i) {
      if (soc <= kSoc[i]) {
        return kV[i - 1] + (soc - kSoc[i - 1]) / (kSoc[i] - kSoc[i - 1]) * (kV[i] - kV[i - 1]);
      }
    }
    return kV[12];
  }

  // Jeden krok symulacji; zwraca napięcie i prąd widziane przez pomiar.
  void step(float dt_s, bool powered, float& v, float& i) {
    const float kFloatV = 4.2f, kPrechargeV = 2.9f, kRechargeV = 4.05f;
    const float kIset = 1.0f, kIterm = 0.1f;

    i = 0.0f;
    if (!present) {
      v = powered ? kFloatV : 0.0f;  // puste gniazdo: na wyjściu TP4056 ~4,2 V
      return;
    }
    const float e = ocv();
    if (!powered) {
      v = e;
      terminated = false;  // po włączeniu zasilania TP4056 zaczyna nowy cykl
      return;
    }
    if (terminated && e < kRechargeV) terminated = false;
    if (!terminated) {
      i = e < kPrechargeV ? kIset / 10.0f : std::min(kIset, (kFloatV - e) / r_ohm);
      if (e >= kPrechargeV && i < kIterm) {
        terminated = true;
        i = 0.0f;
      }
    }
    v = e + i * r_ohm;
    soc = std::min(1.0f, soc + i * dt_s / 3.6f / capacity_mah);
  }
};
