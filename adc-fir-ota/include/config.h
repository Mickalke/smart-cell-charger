#pragma once
#include <Arduino.h>

    
// Piny
constexpr uint8_t ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr uint8_t channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
constexpr uint8_t GPIO_reset = 10;

//Inne ustawienia
constexpr int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
constexpr int ile_probek = 150; //Liczba pomiarów
constexpr int ile_ogniw = 8;
constexpr int kanal_pradu_0 = ile_ogniw; //Pierwszy kanał z prądem ładowania


//FIR
constexpr int ile_probek_bledu = 50; //Pierwsze pomiary po przełączeniu kanału pomijane przez filtr
enum class Filtr { FIR, SREDNIA, MEDIANA };
constexpr Filtr domyslny_filtr = Filtr::FIR;


//U_ogniwa = U_adc * (r_gora + r_dol) / r_dol
struct Dzielnik {
    uint32_t r_gora; 
    uint32_t r_dol;  
};
constexpr Dzielnik dzielniki[ile_ogniw] = {
    {100000, 100000}, //Kanał 0
    {100000, 100000}, //Kanał 1
    {100000, 100000}, //Kanał 2
    {100000, 100000}, //Kanał 3
    {100000, 100000}, //Kanał 4
    {100000, 100000}, //Kanał 5
    {100000, 100000}, //Kanał 6
    {100000, 100000}, //Kanał 7
};





//Odczyt ADC
constexpr uint32_t czas_ustalenia_kanalu = 20;   //Odczekanie po przełączeniu kanału multiplexera
constexpr uint32_t okres_odczytu = 2000;         //Okres timera wyzwalającego odczyt ADC

//OTA
constexpr uint32_t okres_mqtt = 10;


//Kolejka 
constexpr int dlugosc_kolejki = 2;
constexpr int dlugosc_kolejki_wynikow = 2;


//Priorytety tasków
//constexpr UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
constexpr UBaseType_t priorytet_odczytu = 8;
constexpr UBaseType_t priorytet_filtru = 5; //Niżej niż odczyt, żeby filtr nie opóźniał pomiarów
constexpr UBaseType_t priorytet_mqtt = 3;