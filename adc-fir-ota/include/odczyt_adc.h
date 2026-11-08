#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"


//Format stałoprzecinkowy wyników filtru: Q8 = 8 bitów części ułamkowej (rozdzielczość 1/256 mV ~ 4 uV)
//wartość w mV = wynik / 256 (wynik >> Q_FRAC)
constexpr int Q_FRAC = 8;
constexpr int32_t Q_ONE = 1 << Q_FRAC;

//Jedna paczka w kolejce QueueRawData: cała seria - wszystkie próbki ze wszystkich kanałów naraz
//probki[numer kanału][numer próbki], napięcie [mV] całkowite (0..~3300 mieści się w uint16_t)
//16 x 150 x 2 B = 4.8 KB (z int32_t w Q8 było 9.6 KB)
struct PaczkaProbek {
    uint16_t probki[ile_kanalow][ile_probek];
};

//Handler taska odczytu - można go obudzić xTaskNotifyGive(odczyt), np. z MQTT
extern TaskHandle_t odczyt;

//Kolejka z paczkami próbek: odczyt ADC -> filtr FIR (tworzona w main.cpp)
extern QueueHandle_t QueueRawData;

//Wywołać raz w setup(), po utworzeniu QueueRawData
void odczyt_adc_start();
