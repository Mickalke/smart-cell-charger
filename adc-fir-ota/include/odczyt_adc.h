#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"


constexpr int Q_FRAC = 8;
constexpr int32_t Q_ONE = 1 << Q_FRAC;

typedef uint16_t PaczkaProbek[ile_kanalow][ile_probek];

extern TaskHandle_t odczyt;
extern QueueHandle_t QueueRawData;

void odczyt_adc_start();
