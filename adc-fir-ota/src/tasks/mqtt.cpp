#include <Arduino.h>
#include "EspMQTTClient.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "secrets.h"
#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "mqtt.h"
#include "imu.h"
#include "przekaznik.h"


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

    client.subscribe(TEMAT_Przekaznik, [](const String & payload) {
    String p = payload;
    p.trim();
    p.toLowerCase();

    if (p == "0" || p == "off") przekaznik_wylacz_reczne = true;
    else if (p == "1" || p == "on") przekaznik_wylacz_reczne = false;
    else {
        Serial.printf("Nieznane polecenie przekaznika: %s\n", payload.c_str());
        return;
    }
    Serial.printf("Przekaznik recznie: %s\n", przekaznik_wylacz_reczne ? "wylaczony" : "wlaczony");
});

    //client.publish("mytopic/test", "This is a message"); // You can activate the retain flag by setting the third parameter to true

}


static void vMqttTask(void *pvParameters){
    (void)pvParameters;
    uint32_t ostatnia_publikacja = 0;
    for(;;){
        client.loop();

        const uint32_t teraz = millis();
        if (client.isConnected() && teraz - ostatnia_publikacja >= okres_publikacji_imu){
            ostatnia_publikacja = teraz;
            DaneImu d = stan_pobierz().imu;
            char json[160];
            snprintf(json, sizeof(json),
                     "{\"ok\":%d,\"przewrocona\":%d,\"roll\":%.1f,\"pitch\":%.1f,\"przechyl\":%.1f,\"temp\":%.1f}",
                     (int)imu_ok.load(), (int)imu_przewrocona.load(), d.roll, d.pitch, d.przechyl, d.temperatura);
            client.publish(TEMAT_Imu, json);
            client.publish(TEMAT_Stan_przekaznika, przekaznik_zalaczony() ? "1" : "0");
        }
        vTaskDelay(pdMS_TO_TICKS(okres_mqtt));
    }
}


void mqtt_start(){
    //Ustawienia do mqtt
    client.enableDebuggingMessages();
    client.enableLastWillMessage("TestClient/lastwill", "I am going offline");

    xTaskCreate(vMqttTask, "MQTT", 4096, NULL, priorytet_mqtt, &mqtt);
}
