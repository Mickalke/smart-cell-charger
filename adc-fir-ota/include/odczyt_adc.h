#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "config.h"


constexpr int Q_FRAC = 8;
constexpr int32_t Q_ONE = 1 << Q_FRAC;

typedef uint16_t PaczkaProbek[ile_kanalow][ile_probek];

extern TaskHandle_t odczyt;
extern QueueHandle_t QueueRawData;
extern SemaphoreHandle_t mutex_adc; //Multiplekser i ADC: odczyt cykliczny albo zrzut, nigdy oba naraz

void odczyt_adc_start();
