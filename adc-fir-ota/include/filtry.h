#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"


//Liczba współczynników filtru FIR (rząd 50 -> 51 współczynników)
constexpr int FIR_N = 51;

//Okno FIR (ostatnie FIR_N próbek) nie może zahaczać o pomijane pierwsze ile_probek_bledu próbek
static_assert(ile_probek - ile_probek_bledu >= FIR_N, "Za malo probek na filtr FIR");

//Jeden element w kolejce QueueFilteredData: wyniki całej serii, dla każdego kanału tablica dwuelementowa
//wyniki[k][WYNIK_KANAL]   = numer kanału multipleksera: 0..7 -> napięcie ogniwa (po dzielniku), 8..15 -> napięcie = prąd ładowania
//wyniki[k][WYNIK_WARTOSC] = wartość po filtrze FIR [mV] w Q8 (mV = wartość / 256)
constexpr int WYNIK_KANAL = 0;
constexpr int WYNIK_WARTOSC = 1;
typedef int32_t WynikiFiltru[ile_kanalow][2];

//Kolejka z przefiltrowanymi pomiarami: filtr FIR -> dalsze przetwarzanie (tworzona w main.cpp)
extern QueueHandle_t QueueFilteredData;

//Task filtru FIR i jego handler - tworzony w setup(), po utworzeniu kolejek
void filtr_fir(void *pvParameters);
extern TaskHandle_t filtr;
