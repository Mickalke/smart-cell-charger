#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#include "config.h"
#include "imu.h"
#include "przekaznik.h"


TaskHandle_t przekaznik = NULL;
std::atomic<bool> przekaznik_wylacz_reczne{false};
static std::atomic<bool> zalaczony{false};


static void ustaw(bool wl){
    digitalWrite(PIN_przekaznika, wl == przekaznik_aktywny_wysokim ? HIGH : LOW);
    zalaczony = wl;
}


static void przekaznik_task(void *pvParameters){
    (void)pvParameters;

    TickType_t ostatnie_wybudzenie = xTaskGetTickCount();
    for(;;){
        vTaskDelayUntil(&ostatnie_wybudzenie, pdMS_TO_TICKS(okres_przekaznika));

        //Brak odczytu z IMU traktowany jak przewrócenie: bez czujnika nie ładujemy
        const bool wylacz = imu_przewrocona.load() || imu_przegrzana.load() || !imu_ok.load() || przekaznik_wylacz_reczne.load();
        const bool wl = !wylacz;

        if (wl != zalaczony.load()){
            ustaw(wl);
            Serial.printf("Przekaznik: %s (przewrocona=%d, przegrzana=%d, imu_ok=%d, reczne=%d)\n",
                          wl ? "ZALACZONY" : "ROZWARTY",
                          (int)imu_przewrocona.load(), (int)imu_przegrzana.load(), (int)imu_ok.load(),
                          (int)przekaznik_wylacz_reczne.load());
        }
    }
}


void przekaznik_init(){
    gpio_set_level((gpio_num_t)PIN_przekaznika, przekaznik_aktywny_wysokim ? 0 : 1);
    pinMode(PIN_przekaznika, OUTPUT);
    ustaw(false);
}

void przekaznik_start(){
    xTaskCreate(przekaznik_task, "Przekaznik", 3072, NULL, priorytet_przekaznika, &przekaznik);
}

bool przekaznik_zalaczony(){ return zalaczony.load(); }
