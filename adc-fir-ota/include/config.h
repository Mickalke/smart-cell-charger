#pragma once
#include <Arduino.h>

    
// Piny
constexpr uint8_t ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr uint8_t channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
constexpr uint8_t GPIO_reset = 10;

//Inne ustawienia
constexpr int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
constexpr int ile_probek = 150; //Liczba pomiarów

//FIR
constexpr int ile_probek_bledu = 50; //Pierwsze pomiary po przełączeniu kanału pomijane przez filtr

//Podział kanałów multipleksera
//Kanały 0..7  -> napięcie ogniwa 0..7 (przez dzielnik)
//Kanały 8..15 -> napięcie = prąd ładowania ogniwa 0..7
constexpr int ile_ogniw = 8;
constexpr int kanal_pradu_0 = ile_ogniw; //Pierwszy kanał z prądem ładowania

//Rezystory dzielników napięcia ogniw - tylko kanały napięciowe 0..7, każdy kanał osobno
//r_gora - od ogniwa do wejścia ADC, r_dol - od wejścia ADC do masy
//U_ogniwa = U_adc * (r_gora + r_dol) / r_dol
struct Dzielnik {
    uint32_t r_gora; //[Ohm] (uint32_t, bo rezystory > 65535 Ohm)
    uint32_t r_dol;  //[Ohm]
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


//Kolejka 
constexpr int dlugosc_kolejki = 2;
constexpr int dlugosc_kolejki_wynikow = 2;


//Priorytety tasków
//constexpr UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
constexpr UBaseType_t priorytet_odczytu = 8;
constexpr UBaseType_t priorytet_filtru = 5; //Niżej niż odczyt, żeby filtr nie opóźniał pomiarów