#pragma once

#include <cstdint>

// Piny ESP32-C3: takie same jak w adc-fir-ota/include/config.h (rzeczywiste okablowanie).
// GPIO2, GPIO8 i GPIO9 to piny bootstrapping: przy starcie muszą być w stanie wysokim.
constexpr uint8_t kMuxSigPin = 0;                     // ADC1_CH0, wyjście SIG multipleksera
constexpr uint8_t kMuxSelectPins[4] = {21, 7, 6, 5};  // S0..S3, przez konwertery na N-MOSFET
constexpr uint8_t kRelayPin = 10;
constexpr bool kRelayActiveHigh = true;  // TODO: sprawdzić moduł, wiele jest sterowanych stanem niskim
constexpr uint8_t kI2cSdaPin = 8;
constexpr uint8_t kI2cSclPin = 9;

// Kanały multipleksera dla gniazd 1–8: napięcie na C0–C7, prąd (PROG) na C8–C15.
constexpr uint8_t kVoltageChannel[8] = {0, 1, 2, 3, 4, 5, 6, 7};
constexpr uint8_t kCurrentChannel[8] = {8, 9, 10, 11, 12, 13, 14, 15};
