#include <Arduino.h>
#include "EspMQTTClient.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "secrets.h"
#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "mqtt.h"


TaskHandle_t mqtt = NULL;



// Tworzenie obiektu do obsługi mqtt
EspMQTTClient client(
  IP,
  1883,
  USER_NAME,
  USER_PASS,
  "TestClient1"
);


//Funckja od ustawienia temtów mqtt
void onConnectionEstablished(){
  // Subskrypcja tematu od odczytania napięcia na akumulatorach
    client.subscribe(TEMAT_Battery_voltage, [](const String & payload) {
    Serial.print("Odebrano temat: ");
    Serial.println(payload);
    if (payload == "1") xTaskNotifyGive(odczyt);
});

    client.subscribe(TEMAT_Typ_filtra, [](const String & payload) {
    String typ = payload;
    typ.trim();
    typ.toLowerCase();

    if (typ == "fir" || typ == "0") rodzaj_filtru = Filtr::FIR;
    else if (typ == "srednia" || typ == "1") rodzaj_filtru = Filtr::SREDNIA;
    else if (typ == "mediana" || typ == "2") rodzaj_filtru = Filtr::MEDIANA;
    else {
        Serial.printf("Nieznany typ filtra: %s\n", payload.c_str());
        return;
    }
    Serial.printf("Ustawiono filtr: %s\n", typ.c_str());
});

    //client.publish("mytopic/test", "This is a message"); // You can activate the retain flag by setting the third parameter to true

}


static void vMqttTask(void *pvParameters){
    (void)pvParameters;
    for(;;){
        client.loop();
        vTaskDelay(pdMS_TO_TICKS(okres_mqtt));
    }
}


void mqtt_start(){
    //Ustawienia do mqtt
    client.enableDebuggingMessages();
    client.enableLastWillMessage("TestClient/lastwill", "I am going offline");

    xTaskCreate(vMqttTask, "MQTT", 4096, NULL, priorytet_mqtt, &mqtt);
}
