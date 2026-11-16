#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "secrets.h"
#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "mqtt.h"
#include "imu.h"
#include "przekaznik.h"
#include "ladowanie.h"
#include "konsola.h"

#include <WiFi.h>
#include <ArduinoOTA.h>



//Czasy [ms]
uint32_t okres_ota = 150;              //Okres obsługi OTA
uint32_t czas_reconnect_wifi = 5000;   //Odstęp między próbami ponownego połączenia z WiFi


//Hendler ota
TaskHandle_t xOTAUpdateTaskHandle = NULL;

//Kolejka z próbkami z ADC do filtru FIR
QueueHandle_t QueueRawData = NULL;

//Kolejka z przefiltrowanymi napięciami z filtru FIR
QueueHandle_t QueueFilteredData = NULL;

//Skrzynka z najnowszymi wynikami filtru dla logiki ładowania (nadpisywana)
QueueHandle_t QueueLadowanie = NULL;


volatile bool reset_stan = LOW;

uint32_t ReconnetTime = 0;
uint32_t Now_time = 0;

void vOtaTask(void* pvParameters) {
    for(;;) {

        if((WiFi.status() != WL_CONNECTED)){
            Now_time = millis();
            if(Now_time - ReconnetTime >= czas_reconnect_wifi){
                WiFi.reconnect();
                ReconnetTime = Now_time;
            }
        }
        ArduinoOTA.handle();
        vTaskDelay(pdMS_TO_TICKS(okres_ota));
    }
}


void setup(){


    //Przekaźnik rozwarty zanim cokolwiek innego wystartuje
    przekaznik_init();

    Serial.begin(115200);

    IPAddress local_IP(192, 168, 1, 15);
    IPAddress gateway(192, 168, 1, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.config(local_IP, gateway, subnet);
    WiFi.begin(WIFI_name, WIFI_pass);
    ReconnetTime = millis();
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    //Metoda od ArduinoOTA do obsługi OTA (Over-the-Air) aktualizacji
    ArduinoOTA.setHostname("Smart_charger");
    ArduinoOTA.begin();

    mqtt_start();

    

    //Najpierw kolejki, potem taski które z nich korzystają
    QueueRawData = xQueueCreate(dlugosc_kolejki, sizeof(PaczkaProbek));
    QueueFilteredData = xQueueCreate(dlugosc_kolejki_wynikow, sizeof(WynikiFiltru));
    QueueLadowanie = xQueueCreate(1, sizeof(WynikiFiltru));

    xTaskCreate(vOtaTask, "OTA", 2048, NULL, 8, &xOTAUpdateTaskHandle);
    xTaskCreate(filtr_fir, "FiltrFIR", 4096, NULL, priorytet_filtru, &filtr);
    ladowanie_start();
    odczyt_adc_start();
    imu_start();
    przekaznik_start();
    konsola_start();

}

void loop(){

    // Do usunięcia tylko żeby mieć pogląd w terminalu 
    WynikiFiltru wyniki;
    if (xQueueReceive(QueueFilteredData, &wyniki, portMAX_DELAY) == pdTRUE) {
        if (!logi_wlaczone) return; //Wyciszone na czas zrzutu
        for (int k = 0; k < ile_kanalow; k++) {
            Serial.printf("Kanal %2d [C%-2d] (%s): %9.3f mV  odch=%7.2f  p2p=%7.1f mV%s\n", k, pin_mux(k),
                          k < kanal_pradu_0 ? "ogniwo" : "prad  ",
                          wyniki.mv[k] / (float)Q_ONE,
                          wyniki.odchylenie[k], wyniki.miedzyszczytowa[k],
                          (k < kanal_pradu_0 && wyniki.brak_ogniwa[k]) ? "  [BRAK OGNIWA]" : "");
        }
        Serial.println();
        ladowanie_wypisz();
    }


}
