#pragma once

#include <cstdint>

// Piny ESP32-C3: propozycja, do ustalenia w zespole.
// GPIO2, GPIO8 i GPIO9 to piny bootstrapping: przy starcie muszą być w stanie wysokim.
constexpr uint8_t kMuxSigPin = 3;                     // ADC1_CH3, wyjście SIG multipleksera
constexpr uint8_t kMuxSelectPins[4] = {5, 6, 7, 10};  // S0..S3, przez konwertery na N-MOSFET
constexpr uint8_t kRelayPin = 4;
constexpr bool kRelayActiveHigh = true;  // TODO: sprawdzić moduł, wiele jest sterowanych stanem niskim
constexpr uint8_t kI2cSdaPin = 8;
constexpr uint8_t kI2cSclPin = 9;

// Kanały multipleksera dla gniazd 1–8: napięcie na parzystych, prąd (PROG) na nieparzystych.
constexpr uint8_t kVoltageChannel[8] = {0, 2, 4, 6, 8, 10, 12, 14};
constexpr uint8_t kCurrentChannel[8] = {1, 3, 5, 7, 9, 11, 13, 15};
