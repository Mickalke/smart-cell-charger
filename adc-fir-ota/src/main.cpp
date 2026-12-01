#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "stan.h"

#include "secrets.h"
#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "mqtt.h"
#include "imu.h"
#include "przekaznik.h"
#include "konsola.h"
#include "server_task.h"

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
QueueHandle_t QueueImu = NULL;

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

    IPAddress local_IP(192, 168, 0, 67);
    IPAddress gateway(192, 168, 0, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.config(local_IP, gateway, subnet);
    WiFi.begin(WIFI_name, WIFI_pass);
    WiFi.setSleep(false); //Radio bez usypiania: szybsze odpowiedzi strony i stabilniejsze OTA, kosztem większego poboru prądu
    ReconnetTime = millis();
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    //Metoda od ArduinoOTA do obsługi OTA (Over-the-Air) aktualizacji
    ArduinoOTA.setHostname("Smart_charger");
    ArduinoOTA.begin();

    //mqtt_start();

    

    //Najpierw kolejki, potem taski które z nich korzystają
    QueueRawData = xQueueCreate(dlugosc_kolejki, sizeof(PaczkaProbek));
    QueueFilteredData = xQueueCreate(dlugosc_kolejki_wynikow, sizeof(WynikiFiltru));
    QueueImu = xQueueCreate(dlugosc_kolejki_imu, sizeof(DaneImu));

    xTaskCreate(vOtaTask, "OTA", 2048, NULL, priorytet_OTA, &xOTAUpdateTaskHandle);
    xTaskCreate(filtr_fir, "FiltrFIR", 4096, NULL, priorytet_filtru, &filtr);
    stan_start();
    odczyt_adc_start();
    imu_start();
    przekaznik_start();
    konsola_start();
    startServer();

}

void loop(){
    //Pusto: wyniki z QueueFilteredData odbiera tylko stan_task (stan.cpp), który też wypisuje je w terminalu.
    //Drugi odbiorca tej kolejki zabierał wyniki i strona dostawała tylko część pomiarów.
    vTaskDelay(portMAX_DELAY);
}
