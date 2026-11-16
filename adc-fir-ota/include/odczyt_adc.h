#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "config.h"


constexpr int Q_FRAC = 8;
constexpr int32_t Q_ONE = 1 << Q_FRAC;

//Jedna seria pomiarów wszystkich kanałów
struct PaczkaProbek {
    uint32_t start_ms;  //millis() przed pierwszym kanałem
    uint32_t koniec_ms; //millis() po ostatnim kanale
    uint16_t probki[ile_kanalow][ile_probek]; //[mV na pinie ADC]
};

extern TaskHandle_t odczyt;
extern QueueHandle_t QueueRawData;
extern SemaphoreHandle_t mutex_adc; //Multiplekser i ADC: odczyt cykliczny albo zrzut, nigdy oba naraz

void odczyt_adc_start();
