#include <Arduino.h>
#include <Preferences.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#include "config.h"
#include "imu.h"
#include "ladowanie.h"
#include "przekaznik.h"


TaskHandle_t przekaznik = NULL;
std::atomic<bool> przekaznik_wylacz_reczne{false};
//Bit 0: załączony, pozostałe bity: millis() ostatniego przełączenia. Jedna zmienna, żeby inne taski czytały oba naraz
static std::atomic<uint32_t> stan_i_czas{0};


static void ustaw(bool wl){
    digitalWrite(PIN_przekaznika, wl == przekaznik_aktywny_wysokim ? HIGH : LOW);
    stan_i_czas = (millis() & ~1u) | (wl ? 1u : 0u);
}


static void przekaznik_task(void *pvParameters){
    (void)pvParameters;

    //Po starcie najpierw próba obecności: ogniwa mierzone bez ładowania
    bool proba = true;
    uint32_t proba_do = millis() + czas_proby_obecnosci;
    uint32_t koniec_proby = 0;

    TickType_t ostatnie_wybudzenie = xTaskGetTickCount();
    for(;;){
        vTaskDelayUntil(&ostatnie_wybudzenie, pdMS_TO_TICKS(okres_przekaznika));
        const uint32_t teraz = millis();

        //Brak odczytu z IMU traktowany jak przewrócenie: bez czujnika nie ładujemy
        //Alarm logiki ładowania (4,25 V, przetężenie, limit czasu): przekaźnik jest jeden, więc odcina wszystkie gniazda
        const bool alarm = ladowanie_odetnij.load();
        const bool wylacz = imu_przewrocona.load() || !imu_ok.load() || przekaznik_wylacz_reczne.load() || alarm;

        if (proba && (int32_t)(teraz - proba_do) >= 0){
            proba = false;
            koniec_proby = teraz;
        }
        if (!proba && !wylacz && ladowanie_proba.load() && teraz - koniec_proby >= min_odstep_prob){
            proba = true;
            proba_do = teraz + czas_proby_obecnosci;
        }
        const bool wl = !wylacz && !proba;

        if (wl != przekaznik_zalaczony()){
            ustaw(wl);
            Serial.printf("Przekaznik: %s (przewrocona=%d, imu_ok=%d, reczne=%d, alarm=%d, proba=%d)\n",
                          wl ? "ZALACZONY" : "ROZWARTY",
                          (int)imu_przewrocona.load(), (int)imu_ok.load(), (int)przekaznik_wylacz_reczne.load(),
                          (int)alarm, (int)proba);
        }
    }
}


//Ręczne wyłączenie trzymamy w NVS: po restarcie (np. brownout) ładowanie nie wraca samo
constexpr const char *przestrzen_nvs_przekaznika = "przekaznik";

void przekaznik_reczne(bool wylacz){
    przekaznik_wylacz_reczne = wylacz;
    Preferences prefs;
    prefs.begin(przestrzen_nvs_przekaznika, false);
    prefs.putBool("wylaczony", wylacz);
    prefs.end();
}

void przekaznik_init(){
    Preferences prefs;
    prefs.begin(przestrzen_nvs_przekaznika, true);
    przekaznik_wylacz_reczne = prefs.getBool("wylaczony", false);
    prefs.end();
    gpio_set_level((gpio_num_t)PIN_przekaznika, przekaznik_aktywny_wysokim ? 0 : 1);
    pinMode(PIN_przekaznika, OUTPUT);
    ustaw(false);
}

void przekaznik_start(){
    xTaskCreate(przekaznik_task, "Przekaznik", 3072, NULL, priorytet_przekaznika, &przekaznik);
}

bool przekaznik_zalaczony(){ return stan_i_czas.load() & 1u; }

bool przekaznik_stan(uint32_t &zmiana_ms){
    const uint32_t s = stan_i_czas.load();
    zmiana_ms = s & ~1u;
    return s & 1u;
}
