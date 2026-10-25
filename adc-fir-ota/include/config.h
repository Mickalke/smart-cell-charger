#pragma once
#include <Arduino.h>



    
// Pins
constexpr int ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr int channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
constexpr int GPIO_reset = 10;

//Inne ustawienia
constexpr int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
constexpr int ile_probek = 200; //Liczba pomiarów 

//Rezystory

