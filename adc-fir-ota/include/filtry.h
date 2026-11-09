#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include <atomic>
#include "config.h"

extern QueueHandle_t QueueFilteredData;
extern TaskHandle_t filtr;
extern std::atomic<Filtr> rodzaj_filtru;

//Ile współczynników w filtrze FIR
constexpr int FIR_N = 51;
typedef int32_t WynikiFiltru[ile_kanalow];

void filtr_fir(void *pvParameters);
