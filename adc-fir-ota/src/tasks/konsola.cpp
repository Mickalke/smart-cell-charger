#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "przekaznik.h"
#include "ladowanie.h"
#include "konsola.h"


std::atomic<bool> logi_wlaczone{true};

static uint16_t bufor_zrzutu[max_probek_zrzutu];


//Czeka do chwili 'cel' [us]; dłuższe przerwy oddaje innym taskom, końcówkę odlicza aktywnie
static void czekaj_do(uint32_t cel){
    for(;;){
        int32_t zostalo = (int32_t)(cel - micros());
        if (zostalo <= 0) return;
        if (zostalo > 2000) vTaskDelay(1);
    }
}


//Seria n próbek z jednego kanału multipleksera z częstotliwością fs [Hz] (fs = 0: najszybciej jak się da)
static void zrzut(int kanal, int n, uint32_t fs){
    if (kanal < 0 || kanal >= ile_kanalow || n < 16 || n > max_probek_zrzutu){
        Serial.printf("Zle parametry: kanal 0-%d, n 16-%d\n", ile_kanalow - 1, max_probek_zrzutu);
        return;
    }

    const uint32_t okres_us = fs ? 1000000UL / fs : 0;
    //Szybki zrzut odlicza czas aktywnie i nie oddaje procesora; dłużej niż ~4 s obudziłby watchdoga
    if (okres_us < 2000 && (uint64_t)n * (okres_us ? okres_us : 60) > 4000000ULL){
        Serial.println("Za dlugi szybki zrzut (> 4 s): zmniejsz n albo fs (fs <= 500 Hz moze trwac dowolnie dlugo)");
        return;
    }

    logi_wlaczone = false;
    xSemaphoreTake(mutex_adc, portMAX_DELAY); //Cykliczny odczyt czeka, aż skończymy

    const uint8_t adr = adres_mux_esp(kanal);
    digitalWrite(channel[0], (adr & 0b0001) >> 0);
    digitalWrite(channel[1], (adr & 0b0010) >> 1);
    digitalWrite(channel[2], (adr & 0b0100) >> 2);
    digitalWrite(channel[3], (adr & 0b1000) >> 3);
    vTaskDelay(pdMS_TO_TICKS(czas_ustalenia_kanalu));

    //Na czas zrzutu priorytet jak cykliczny odczyt, żeby inne taski nie rozjeżdżały odstępów między próbkami
    const UBaseType_t stary_priorytet = uxTaskPriorityGet(NULL);
    vTaskPrioritySet(NULL, priorytet_odczytu);

    const uint32_t start = micros();
    uint32_t cel = start;
    for (int i = 0; i < n; i++){
        if (okres_us){
            czekaj_do(cel);
            cel += okres_us;
        }
        bufor_zrzutu[i] = (uint16_t)analogReadMilliVolts(ADC_SIG);
    }
    const uint32_t czas_us = micros() - start;

    vTaskPrioritySet(NULL, stary_priorytet);
    xSemaphoreGive(mutex_adc);

    //Rzeczywista częstotliwość: zadana, chyba że ADC nie nadążył (wtedy z pomiaru czasu)
    const bool nadazyl = okres_us && czas_us <= (uint32_t)n * okres_us;
    const float fs_rzecz = nadazyl ? 1e6f / okres_us : (n - 1) * 1e6f / czas_us;
    if (okres_us && !nadazyl) Serial.println("Uwaga: ADC nie nadazyl z zadana fs, podaje zmierzona");
    const float skala = kanal < kanal_pradu_0
        ? (dzielniki[kanal].r_gora + dzielniki[kanal].r_dol) / (float)dzielniki[kanal].r_dol
        : 1.0f;

    Serial.printf("\nZRZUT_START kanal=%d n=%d fs=%.2f czas_us=%lu skala=%.4f przekaznik=%d\n",
                  kanal, n, fs_rzecz, (unsigned long)czas_us, skala, (int)przekaznik_zalaczony());
    for (int i = 0; i < n; i++){
        Serial.println(bufor_zrzutu[i]);
        if ((i & 255) == 255) vTaskDelay(1); //Nie zapychamy USB i nie głodzimy innych tasków
    }
    Serial.println("ZRZUT_KONIEC");

    logi_wlaczone = true;
}


//Trzyma multiplekser na jednym kanale i co 0,5 s wypisuje odczyt ADC, do pomiarów multimetrem.
//Kończy się po naciśnięciu Enter. Na ten czas cykliczny odczyt stoi (mutex ADC).
static void trzymaj_kanal(int kanal){
    if (kanal < 0 || kanal >= ile_kanalow){
        Serial.printf("Zly kanal: 0-%d\n", ile_kanalow - 1);
        return;
    }
    logi_wlaczone = false;
    xSemaphoreTake(mutex_adc, portMAX_DELAY);
    const uint8_t adr = adres_mux_esp(kanal);
    const int c = pin_mux(kanal);
    for (int b = 0; b < 4; b++) digitalWrite(channel[b], (adr >> b) & 1);
    Serial.printf("\nTRZYMAM kanal %d -> pin multipleksera C%d\n", kanal, c);
    Serial.printf("ESP wystawia S0=%d S1=%d S2=%d S3=%d (na multiplekserze po konwerterach: %d %d %d %d)\n",
                  adr & 1, (adr >> 1) & 1, (adr >> 2) & 1, (adr >> 3) & 1,
                  c & 1, (c >> 1) & 1, (c >> 2) & 1, (c >> 3) & 1);
    Serial.println("Enter konczy.");
    while (Serial.available()) Serial.read();
    for (;;){
        uint32_t suma = 0;
        for (int i = 0; i < 64; i++) suma += analogReadMilliVolts(ADC_SIG);
        Serial.printf("  kanal %2d [C%-2d]: %4lu mV na pinie ADC\n", kanal, pin_mux(kanal), (unsigned long)(suma / 64));
        bool koniec = false;
        for (int t = 0; t < 10 && !koniec; t++){
            vTaskDelay(pdMS_TO_TICKS(50));
            while (Serial.available()){
                char z = (char)Serial.read();
                if (z == '\n' || z == '\r') koniec = true;
            }
        }
        if (koniec) break;
    }
    xSemaphoreGive(mutex_adc);
    logi_wlaczone = true;
    Serial.println("Koniec trzymania kanalu");
}


static void pomoc(){
    Serial.println(
        "Komendy:\n"
        "  zrzut <kanal> [n=2048] [fs=1000]  surowe probki ADC [mV na pinie] z jednego kanalu, fs=0 -> max szybkosc\n"
        "  prog <mV>                         prog odchylenia std dla braku ogniwa (0 = wylaczone)\n"
        "  przekaznik on|off                 reczne zalaczenie / rozwarcie przekaznika\n"
        "  logi on|off                       wypisywanie pomiarow i IMU\n"
        "  stan                              stan gniazd z logiki ladowania\n"
        "  kanal <0-15>                      trzyma multiplekser na kanale (pomiar multimetrem), Enter konczy\n"
        "  kasuj <gniazdo 1-8>               skasowanie bledu w gniezdzie\n"
        "  pomoc");
}


static void wykonaj(String linia){
    linia.trim();
    if (linia.length() == 0) return;

    char kom[16] = {};
    long a = -1, b = -1, c = -1;
    char tekst[8] = {};
    sscanf(linia.c_str(), "%15s", kom);
    String k = String(kom);
    k.toLowerCase();

    if (k == "zrzut"){
        int ile = sscanf(linia.c_str(), "%*s %ld %ld %ld", &a, &b, &c);
        if (ile < 1){ pomoc(); return; }
        zrzut((int)a, ile >= 2 ? (int)b : 2048, ile >= 3 ? (uint32_t)c : 1000);
    }
    else if (k == "prog"){
        float p = 0;
        if (sscanf(linia.c_str(), "%*s %f", &p) == 1 && p >= 0){
            prog_odchylenia = p;
            Serial.printf("Prog odchylenia: %.2f mV%s\n", p, p > 0 ? "" : " (wykrywanie wylaczone)");
        } else {
            Serial.printf("Prog odchylenia: %.2f mV\n", prog_odchylenia.load());
        }
    }
    else if (k == "kanal"){
        if (sscanf(linia.c_str(), "%*s %ld", &a) != 1){ pomoc(); return; }
        trzymaj_kanal((int)a);
    }
    else if (k == "stan"){
        ladowanie_wypisz();
    }
    else if (k == "kasuj"){
        if (sscanf(linia.c_str(), "%*s %ld", &a) != 1 || a < 1 || a > ile_ogniw){ pomoc(); return; }
        ladowanie_kasuj_blad((int)a - 1);
        Serial.printf("Kasowanie bledu w gniezdzie %ld\n", a);
    }
    else if (k == "przekaznik" || k == "logi"){
        sscanf(linia.c_str(), "%*s %7s", tekst);
        String t = String(tekst);
        t.toLowerCase();
        if (t != "on" && t != "off"){ pomoc(); return; }
        if (k == "przekaznik"){
            przekaznik_reczne(t == "off");
            Serial.printf("Przekaznik recznie: %s (zapamietane po restarcie)\n", t.c_str());
        } else {
            logi_wlaczone = (t == "on");
        }
    }
    else {
        pomoc();
    }
}


static void konsola_task(void *pvParameters){
    (void)pvParameters;
    String linia;
    for(;;){
        while (Serial.available()){
            char z = (char)Serial.read();
            if (z == '\n' || z == '\r'){
                wykonaj(linia);
                linia = "";
            } else if (linia.length() < 64){
                linia += z;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}


void konsola_start(){
    xTaskCreate(konsola_task, "Konsola", 4096, NULL, priorytet_konsoli, NULL);
}
