#pragma once

#include <esp_adc_cal.h>

#include "raw_frame.h"

// Wspólne obliczenia na surowych próbkach, żeby każde zadanie dostawało te same liczby.
constexpr adc_atten_t kAdcAtten = ADC_ATTEN_DB_12;

// Raz przed startem zadań: kalibracja ADC z eFuse i współczynniki filtru FIR.
void adc_dsp_init();

// Dolnoprzepustowy FIR (okienkowany sinc, okno Hamminga) na serii próbek kanału:
// wyjście filtru dla ostatniej próbki serii, w kodach ADC (ułamkowo).
float adc_fir(const uint16_t* samples, int count);

// Kod ADC (także ułamkowy, po filtrze) → mV z kalibracją eFuse.
float adc_raw_to_mv(float raw);

// Skrót: FIR na kanale ramki i przeliczenie na mV.
float adc_channel_mv(const RawFrame& frame, int ch);
