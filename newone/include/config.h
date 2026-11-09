#pragma once
#include <Arduino.h>

    
// Piny
constexpr uint8_t ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr uint8_t channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
constexpr uint8_t GPIO_reset = 10;
constexpr uint8_t I2C_SDA = 8;       //MPU6050 SDA
constexpr uint8_t I2C_SCL = 9;       //MPU6050 SCL
constexpr uint8_t PIN_przekaznika = 4; //Przekaźnik odcinający 5 V modułom TP4056
constexpr bool przekaznik_aktywny_wysokim = true; //TODO: sprawdzić moduł, wiele jest sterowanych stanem niskim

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
constexpr uint32_t okres_publikacji_imu = 1000; //[ms]


//Kolejka 
constexpr int dlugosc_kolejki = 2;
constexpr int dlugosc_kolejki_wynikow = 2;


//IMU MPU6050
constexpr uint8_t MPU_adres = 0x68;          //AD0 do GND; 0x69 gdy AD0 do VCC
constexpr uint32_t I2C_czestotliwosc = 400000;
constexpr uint32_t okres_imu = 100;          //[ms]
constexpr int ile_probek_kalibracji = 200;   //Kalibracja żyroskopu przy starcie (ładowarka musi stać nieruchomo)
constexpr float imu_alfa = 0.98f;            //Filtr komplementarny: waga żyroskopu
constexpr float max_kat_przechylu = 30.0f;   //[°] powyżej tego ładowarka uznana za przewróconą
constexpr uint32_t czas_przechylu = 2000;    //[ms] tyle musi trwać przechył, żeby wyłączyć ładowanie
constexpr uint32_t czas_powrotu = 3000;      //[ms] tyle musi stać prosto, żeby ładowanie wróciło
constexpr uint32_t okres_logu_imu = 1000;    //[ms] wypisywanie kątów w terminalu, 0 = wyłączone

//Przekaźnik
constexpr uint32_t okres_przekaznika = 100;  //[ms]


//Priorytety tasków
//constexpr UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
constexpr UBaseType_t priorytet_odczytu = 8;
constexpr UBaseType_t priorytet_filtru = 5; //Niżej niż odczyt, żeby filtr nie opóźniał pomiarów
constexpr UBaseType_t priorytet_mqtt = 3;
constexpr UBaseType_t priorytet_imu = 6;
constexpr UBaseType_t priorytet_przekaznika = 7; //Wyżej niż IMU, żeby wyłączenie nie czekało