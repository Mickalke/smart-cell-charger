#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "secrets.h"
#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"

#include <WiFi.h>
#include <ArduinoOTA.h>


//#include "EspMQTTClient.h"




//Czasy [ms]
uint32_t okres_ota = 150;              //Okres obsługi OTA


//Hendler ota
TaskHandle_t xOTAUpdateTaskHandle = NULL;

//Kolejka z próbkami z ADC do filtru FIR
QueueHandle_t QueueRawData = NULL;

//Kolejka z przefiltrowanymi napięciami z filtru FIR
QueueHandle_t QueueFilteredData = NULL;


volatile bool reset_stan = LOW;



//Tematy
// #define TEMAT_Battery_voltage "charger/napiecie/akumulator"

// Tworzenie obiektu do obsługi mqtt
// EspMQTTClient client(
//   WIFI_name,
//   WIFI_pass,
//   IP,
//   USER_NAME,
//   USER_PASS,
//   "TestClient1",
//    1883
// );


void vOtaTask(void* pvParameters) {
    for(;;) {
        ArduinoOTA.handle();
        vTaskDelay(pdMS_TO_TICKS(okres_ota));
    }
}


void setup(){


    Serial.begin(115200);
    pinMode(GPIO_reset,OUTPUT);
    digitalWrite(GPIO_reset,reset_stan);

    IPAddress local_IP(192, 168, 1, 15);
    IPAddress gateway(192, 168, 1, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.config(local_IP, gateway, subnet);
    WiFi.begin(WIFI_name, WIFI_pass);
    delay(1000);
    //Jeśli płytka to ESP32-C3 SuperMini i nie łączy się mimo dobrego hasła - odkomentuj (słaba antena)
    //WiFi.setTxPower(WIFI_POWER_8_5dBm);


    //Metoda od ArduinoOTA do obsługi OTA (Over-the-Air) aktualizacji
    //ArduinoOTA.setHostname("Smart_charger");
    //ArduinoOTA.begin();

    //Ustawienia do mqtt
    // client.enableDebuggingMessages();
    // client.enableHTTPWebUpdater();
    // client.enableOTA();
    // client.enableLastWillMessage("TestClient/lastwill", "I am going offline");

    xTaskCreate(vOtaTask, "OTA", 2048, NULL, 8, &xOTAUpdateTaskHandle);

    //Najpierw kolejki, potem taski które z nich korzystają
    QueueRawData = xQueueCreate(dlugosc_kolejki, sizeof(PaczkaProbek));
    QueueFilteredData = xQueueCreate(dlugosc_kolejki_wynikow, sizeof(WynikiFiltru));

    xTaskCreate(filtr_fir, "FiltrFIR", 4096, NULL, priorytet_filtru, &filtr);
    odczyt_adc_start();

}

//Funckja od ustawienia temtów mqtt
// void onConnectionEstablished(){
//   // Subskrypcja tematu od odczytania napięcia na akumulatorach
//     client.subscribe(TEMAT_Battery_voltage, [](const String & payload) {
//     Serial.print("Odebrano temat: ");
//     Serial.println(payload);
//
//     if (payload == "1") {
//       xTaskNotifyGive(battery);
//     }
//
//   });
//
//
//   // Publish a message to "mytopic/test"
//     client.publish("mytopic/test", "This is a message"); // You can activate the retain flag by setting the third parameter to true
//
//   // Execute delayed instructions
//     client.executeDelayed(5 * 1000, []() {
//     client.publish("mytopic/wildcardtest/test123", "This is a message sent 5 seconds later");
//   });
// }

void loop(){

    // client.loop();
  
    // Do usunięcia tylko żeby mieć pogląd w terminalu 
    WynikiFiltru wyniki;
    if (xQueueReceive(QueueFilteredData, wyniki, portMAX_DELAY) == pdTRUE) {
        for (int k = 0; k < ile_kanalow; k++) {
            Serial.printf("Kanal %2ld (%s): %.3f mV\n", (long)wyniki[k][WYNIK_KANAL],
                          wyniki[k][WYNIK_KANAL] < kanal_pradu_0 ? "ogniwo" : "prad  ",
                          wyniki[k][WYNIK_WARTOSC] / (float)Q_ONE);
        }
        Serial.println();
    }


}
