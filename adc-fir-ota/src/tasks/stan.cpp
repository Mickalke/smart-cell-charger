#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "imu.h"
#include "konsola.h"
#include "stan.h"

static StanLadowarki stan = {};
static portMUX_TYPE stan_mux = portMUX_INITIALIZER_UNLOCKED;

static void loguj_wyniki(const WynikiFiltru &w){
    if (!logi_wlaczone) return;
    for (int k = 0; k < ile_kanalow; k++) {
        Serial.printf("Kanal %2d (%s): %9.3f mV  odch=%7.2f  p2p=%7.1f mV%s\n", k,
                      k < kanal_pradu_0 ? "ogniwo" : "prad  ",
                      w.mv[k] / (float)Q_ONE,
                      w.odchylenie[k], w.miedzyszczytowa[k],
                      (k < kanal_pradu_0 && w.brak_ogniwa[k]) ? "  [BRAK OGNIWA]" : "");
    }
    Serial.println();
}

static void stan_task(void *pvParameters){
    (void)pvParameters;
    static WynikiFiltru wyniki;
    DaneImu d;

    for(;;){
        if (xQueueReceive(QueueImu, &d, pdMS_TO_TICKS(50)) == pdTRUE){
            while (xQueueReceive(QueueImu, &d, 0) == pdTRUE) {} //Zostaje najnowsza próbka
            portENTER_CRITICAL(&stan_mux);
            stan.imu = d;
            stan.ma_imu = true;
            stan.imu_ts = millis();
            portEXIT_CRITICAL(&stan_mux);
        }
        if (xQueueReceive(QueueFilteredData, &wyniki, 0) == pdTRUE){
            portENTER_CRITICAL(&stan_mux);
            stan.wyniki = wyniki;
            stan.ma_wyniki = true;
            stan.wyniki_ts = millis();
            portEXIT_CRITICAL(&stan_mux);
            loguj_wyniki(wyniki);
        }
    }
}

StanLadowarki stan_pobierz(){
    StanLadowarki kopia;
    portENTER_CRITICAL(&stan_mux);
    kopia = stan;
    portEXIT_CRITICAL(&stan_mux);
    return kopia;
}

void stan_start(){
    xTaskCreate(stan_task, "Stan", 4096, NULL, priorytet_stanu, NULL);
}