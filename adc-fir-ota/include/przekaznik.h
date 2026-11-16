#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <atomic>

extern TaskHandle_t przekaznik;
extern std::atomic<bool> przekaznik_wylacz_reczne; //Polecenie z MQTT: true = wyłącz ładowanie

void przekaznik_init();   //Wywołać jako pierwsze w setup(): przekaźnik rozwarty
void przekaznik_start();
bool przekaznik_zalaczony();
bool przekaznik_stan(uint32_t &zmiana_ms); //Stan i millis() ostatniego przełączenia, odczytane razem
