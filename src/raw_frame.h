#pragma once

#include <cstdint>

// Surowe odczyty ADC wszystkich kanałów multipleksera. Zadanie pomiarowe tylko je zbiera
// i kopię wysyła kolejką do każdego zadania, które ich potrzebuje; każde liczy dla siebie
// (filtr FIR i przeliczenie na mV: adc_dsp.h).
constexpr int kRawChannels = 16;
constexpr int kRawSamples = 256;  // próbek na kanał; jedna kopia ramki to ok. 8 KB

struct RawFrame {
  uint32_t timestamp_ms = 0;
  bool chargers_powered = false;  // stan przekaźnika w chwili wysłania ramki
  uint32_t relay_change_ms = 0;   // ostatnie przełączenie przekaźnika
  bool measured[kRawChannels] = {};
  uint32_t channel_ms[kRawChannels] = {};             // początek pomiaru kanału
  uint16_t samples[kRawChannels][kRawSamples] = {};  // kody ADC 0–4095
};

// Czy kanał zmierzono po ostatnim przełączeniu przekaźnika (czyli w obecnym stanie ładowarek).
inline bool raw_channel_fresh(const RawFrame& f, int ch) {
  return f.measured[ch] && static_cast<int32_t>(f.channel_ms[ch] - f.relay_change_ms) >= 0;
}
