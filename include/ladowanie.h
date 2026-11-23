#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include <atomic>
#include "charge_types.h"

//Logika ładowania (biblioteka ChargeLogic): stan gniazd, czasy, mAh, SoC, pojemność, zabezpieczenia.
//Dane bierze ze skrzynki QueueLadowanie, do której task filtru wpisuje każdą serię pomiarów.

extern TaskHandle_t ladowanie;
extern QueueHandle_t QueueLadowanie;

//Prośby do taska przekaźnika
extern std::atomic<bool> ladowanie_odetnij; //Błąd w którymś gnieździe: odciąć zasilanie ładowarek
extern std::atomic<bool> ladowanie_proba;   //Krótkie rozwarcie przekaźnika, żeby sprawdzić obecność ogniw

void ladowanie_start();

//Najnowszy stan wszystkich gniazd (dla MQTT / WWW), bezpieczne z innych tasków
charge::ChargerSummary ladowanie_podsumowanie();

//Skasowanie błędu w gnieździe 0-7 (np. polecenie z MQTT / WWW)
void ladowanie_kasuj_blad(int gniazdo);

//Tabela stanu gniazd na port szeregowy
void ladowanie_wypisz();
