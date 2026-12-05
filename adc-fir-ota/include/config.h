#pragma once
#include <Arduino.h>

    
// Piny
constexpr uint8_t ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr uint8_t channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
constexpr uint8_t I2C_SDA = 8;       //MPU6050 SDA
constexpr uint8_t I2C_SCL = 9;       //MPU6050 SCL
constexpr uint8_t PIN_przekaznika = 10; //Przekaźnik odcinający 5 V modułom TP4056
constexpr bool przekaznik_aktywny_wysokim = true; //Moduł sterowany stanem niskim

//Inne ustawienia
constexpr int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
constexpr int ile_probek = 105; //Liczba pomiarów
constexpr int ile_ogniw = 8;
constexpr int kanal_pradu_0 = ile_ogniw; //Pierwszy kanał z prądem ładowania


//FIR
constexpr int ile_probek_bledu = 30; //Pierwsze pomiary po przełączeniu kanału pomijane przez filtr
enum class Filtr { FIR, SREDNIA, MEDIANA };
constexpr Filtr domyslny_filtr = Filtr::FIR; //Domyślny filtr po starcie ładowarki


//U_ogniwa = U_adc * (r_gora + r_dol) / r_dol
struct Dzielnik {
    uint32_t r_gora; 
    uint32_t r_dol;  
};
constexpr Dzielnik dzielniki[ile_ogniw] = {
    {103130, 100000}, //Kanał 0
    {107420, 100000}, //Kanał 1
    {103520, 100000}, //Kanał 2
    {107030, 100000}, //Kanał 3
    {103160, 100000}, //Kanał 4
    {104690, 100000}, //Kanał 5
    {103160, 100000}, //Kanał 6
    {103130, 100000}, //Kanał 7
};

// constexpr Dzielnik dzielniki[ile_ogniw] = {
//     {100000, 100000}, //Kanał 0
//     {100000, 100000}, //Kanał 1
//     {100000, 100000}, //Kanał 2
//     {100000, 100000}, //Kanał 3
//     {100000, 100000}, //Kanał 4
//     {100000, 100000}, //Kanał 5
//     {100000, 100000}, //Kanał 6
//     {100000, 100000}, //Kanał 7
// };





//Wykrywanie braku ogniwa: pusty koszyk TP4056 oscyluje, ogniwo daje stałe napięcie
//Kryterium: odchylenie standardowe surowych próbek kanału napięcia (w mV po dzielniku, czyli na ogniwie)
constexpr float domyslny_prog_odchylenia = 10.0f; //[mV] 0 = wykrywanie wyłączone; ustawić po pomiarach (komenda "prog")
constexpr int ile_pomiarow_brak = 3;             //Tyle pomiarów z rzędu ponad progiem -> brak ogniwa (0 mV)
constexpr int ile_pomiarow_jest = 3;             //Tyle pomiarów z rzędu poniżej progu -> ogniwo jest

//Zrzut surowych próbek do analizy widma (komenda "zrzut")
constexpr int max_probek_zrzutu = 8192;          //Bufor uint16_t: 16 KB



//Odczyt ADC
constexpr uint32_t czas_ustalenia_kanalu = 100;   //Odczekanie po przełączeniu kanału multiplexera
constexpr uint32_t okres_odczytu = 1000;         //Okres timera wyzwalającego odczyt ADC

//OTA
constexpr uint32_t okres_mqtt = 10;
constexpr uint32_t okres_publikacji_imu = 1000; //[ms]


//Kolejka 
constexpr int dlugosc_kolejki = 2;
constexpr int dlugosc_kolejki_wynikow = 2;
constexpr int dlugosc_kolejki_imu = 5;


//IMU MPU6050
constexpr uint8_t MPU_adres = 0x68;          //AD0 do GND; 0x69 gdy AD0 do VCC
constexpr uint32_t I2C_czestotliwosc = 400000;
constexpr float max_temperatura = 60.0f;     //[°C] temperatura z MPU6050, powyżej przekaźnik jest rozwierany
constexpr float temperatura_powrotu = 55.0f; //[°C] ładowanie wraca dopiero po ostygnięciu poniżej tej wartości
constexpr uint32_t okres_imu = 100;          //[ms]
constexpr int ile_probek_kalibracji = 200;   //Kalibracja żyroskopu przy starcie (ładowarka musi stać nieruchomo)
constexpr float imu_alfa = 0.98f;            //Filtr komplementarny: waga żyroskopu
constexpr float max_kat_przechylu = 30.0f;   //[°] powyżej tego ładowarka uznana za przewróconą
constexpr uint32_t czas_przechylu = 500;    //[ms] tyle musi trwać przechył, żeby wyłączyć ładowanie
constexpr uint32_t czas_powrotu = 3000;      //[ms] tyle musi stać prosto, żeby ładowanie wróciło
constexpr uint32_t okres_logu_imu = 1000;    //[ms] wypisywanie kątów w terminalu, 0 = wyłączone

//Przekaźnik
constexpr uint32_t okres_przekaznika = 100;  //[ms]

//Szacowanie stanu i czasu ładowania (TP4056, ogniwo Li-ion)
constexpr float pojemnosc_ogniwa_mah = 2850.0f;     //Wpisz swoją pojemność
constexpr float prad_zadany_ma = 1000.0f;           //Prąd CC modułu: I[mA] = 1,2e6 / R_PROG[ohm]
constexpr float mA_na_wolt = 1000.0f;               //Ile mA odpowiada 1 V na kanale prądu
constexpr float prog_pradu_ladowania_ma = 20.0f;    //Poniżej: ładunek nie płynie (Twój szum to 21-30 mA)
constexpr float napiecie_cv_mv = 4150.0f;
constexpr float napiecie_pelne_mv = 4100.0f;
constexpr float soc_poczatek_cv = 80.0f;
constexpr float tau_cv_min = 20.0f;
constexpr uint32_t waznosc_pomiarow_ms = 5000;
constexpr uint32_t waznosc_imu_ms = 1000;


//Priorytety tasków
//constexpr UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
constexpr UBaseType_t priorytet_odczytu = 17;
constexpr UBaseType_t priorytet_filtru = 5; //Niżej niż odczyt, żeby filtr nie opóźniał pomiarów
constexpr UBaseType_t priorytet_mqtt = 3;
constexpr UBaseType_t priorytet_imu = 6;
constexpr UBaseType_t priorytet_przekaznika = 15; //Wyżej niż IMU, żeby wyłączenie nie czekało
constexpr UBaseType_t priorytet_stanu = 10;
constexpr UBaseType_t priorytet_OTA = 5;
constexpr UBaseType_t priorytet_konsoli = 2;