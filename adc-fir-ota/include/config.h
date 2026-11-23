#pragma once
#include <Arduino.h>

    
// Piny
constexpr uint8_t ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
constexpr uint8_t channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
//Inne ustawienia
constexpr int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
constexpr int ile_probek = 70; //Liczba pomiarów
constexpr int ile_ogniw = 8;
constexpr int kanal_pradu_0 = ile_ogniw; //Pierwszy kanał z prądem ładowania

//Mapowanie kanału logicznego (0-7: napięcie gniazd 1-8 -> C8-C15, 8-15: prąd gniazd 1-8 -> C0-C7)
//oraz uwzględnienie odwrócenia bitów S0-S3 przez konwertery na N-MOSFET.
constexpr bool adres_odwrocony = true;
constexpr int pin_mux(int kanal){
    return (kanal < kanal_pradu_0) ? (kanal + 8) : (kanal - 8);
}
constexpr uint8_t adres_mux_esp(int kanal){
    const int c = pin_mux(kanal);
    return adres_odwrocony ? (uint8_t)((~c) & 0x0F) : (uint8_t)(c & 0x0F);
}
constexpr uint8_t I2C_SDA = 8;       //MPU6050 SDA
constexpr uint8_t I2C_SCL = 9;       //MPU6050 SCL
constexpr uint8_t PIN_przekaznika = 10; //Przekaźnik odcinający 5 V modułom TP4056
constexpr bool przekaznik_aktywny_wysokim = true; //Moduł sterowany stanem niskim


//FIR
constexpr int ile_probek_bledu = 20; //Pierwsze pomiary po przełączeniu kanału pomijane przez filtr
enum class Filtr { FIR, SREDNIA, MEDIANA };
constexpr Filtr domyslny_filtr = Filtr::MEDIANA; //Domyślny filtr po starcie ładowarki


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





//Wykrywanie braku ogniwa: pusty koszyk TP4056 oscyluje, ogniwo daje stałe napięcie
//Kryterium: odchylenie standardowe surowych próbek kanału napięcia (w mV po dzielniku, czyli na ogniwie)
constexpr float domyslny_prog_odchylenia = 0.0f; //[mV] 0 = wykrywanie wyłączone; ustawić po pomiarach (komenda "prog")
constexpr int ile_pomiarow_brak = 3;             //Tyle pomiarów z rzędu ponad progiem -> brak ogniwa (0 mV)
constexpr int ile_pomiarow_jest = 3;             //Tyle pomiarów z rzędu poniżej progu -> ogniwo jest

//Zrzut surowych próbek do analizy widma (komenda "zrzut")
constexpr int max_probek_zrzutu = 8192;          //Bufor uint16_t: 16 KB
constexpr UBaseType_t priorytet_konsoli = 2;


//Odczyt ADC
constexpr uint32_t czas_ustalenia_kanalu = 70;   //Odczekanie po przełączeniu kanału multiplexera
constexpr uint32_t okres_odczytu = 1000;         //Okres timera wyzwalającego odczyt ADC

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
//Próba obecności: przekaźnik rozwarty, żeby odróżnić puste gniazdo (~0 V) od naładowanego ogniwa.
//Musi zmieścić czas_ustalenia_po_rozwarciu i dwie pełne serie pomiarów (2 x ok. 1,2 s)
constexpr uint32_t czas_proby_obecnosci = 6000;  //[ms]
constexpr uint32_t min_odstep_prob = 10000;      //[ms] najkrótsza przerwa między próbami

//Logika ładowania
constexpr uint32_t okres_ladowania = 1000;             //[ms] najdłuższa przerwa między przebiegami logiki
constexpr uint32_t okres_zapisu_licznikow = 600000;    //[ms] zapis liczników do NVS (flash ma ograniczoną liczbę zapisów)
//Seria zaczęta wcześniej niż tyle po przełączeniu przekaźnika jest pomijana (do sprawdzenia na sprzęcie):
constexpr uint32_t czas_ustalenia_po_rozwarciu = 2000; //[ms] kondensator na wyjściu TP4056 rozładowuje się przez dzielnik
constexpr uint32_t czas_ustalenia_po_zalaczeniu = 300; //[ms] start TP4056


//Priorytety tasków
//constexpr UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
constexpr UBaseType_t priorytet_odczytu = 15;
constexpr UBaseType_t priorytet_filtru = 5; //Niżej niż odczyt, żeby filtr nie opóźniał pomiarów
constexpr UBaseType_t priorytet_ladowania = 4; //Zaraz po filtrze, przed komunikacją
constexpr UBaseType_t priorytet_mqtt = 3;
constexpr UBaseType_t priorytet_imu = 6;
constexpr UBaseType_t priorytet_przekaznika = 20; //Wyżej niż IMU, żeby wyłączenie nie czekało