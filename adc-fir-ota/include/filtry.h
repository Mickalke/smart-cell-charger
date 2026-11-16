#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include <atomic>
#include "config.h"

extern QueueHandle_t QueueFilteredData;
extern QueueHandle_t QueueLadowanie; //Skrzynka (długość 1) z najnowszymi wynikami dla logiki ładowania
extern TaskHandle_t filtr;
extern std::atomic<Filtr> rodzaj_filtru;

//Ile współczynników w filtrze FIR
constexpr int FIR_N = 51;
struct WynikiFiltru {
    uint32_t start_ms;                //Czas pomiaru serii, przepisany z PaczkaProbek
    uint32_t koniec_ms;
    int32_t mv[ile_kanalow];          //Wynik filtru, mV w Q8 (napięcia już po dzielniku)
    float odchylenie[ile_kanalow];    //Odchylenie standardowe surowych próbek [mV] (napięcia po dzielniku)
    float miedzyszczytowa[ile_kanalow]; //Max - min surowych próbek [mV] (napięcia po dzielniku)
    bool brak_ogniwa[ile_ogniw];      //true -> mv ustawione na 0
};

extern std::atomic<float> prog_odchylenia; //[mV], 0 = wykrywanie braku ogniwa wyłączone

void filtr_fir(void *pvParameters);
