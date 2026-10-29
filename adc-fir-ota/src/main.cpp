#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc_cal.h"

#include "secrets.h"
#include "config.h"

#include <WiFi.h>
#include <ArduinoOTA.h>


//Bufor w RAM na surowe próbki z wszystkich kanałów (surowe wartości ADC 0-4095)
static uint16_t probki_adc[ile_kanalow][ile_probek];
//Format stałoprzecinkowy Q16.16: wartość [mV] = probki_mv_q16 / 2^Q_BITY
constexpr int Q_BITY = 16;
//Bufor w RAM na próbki przeliczone na mV w formacie Q16.16
static int32_t probki_mv_q16[ile_kanalow][ile_probek];

//Ustawienia sprzętowe ADC
const adc_atten_t adc_tlumienie = ADC_ATTEN_DB_12; //(dawniej ADC_ATTEN_DB_11) //Tłumienie: mniejsze = dokładniej, ale węższy zakres
esp_adc_cal_characteristics_t adc_kalibracja;     //Charakterystyka z kalibracji zapisanej w eFuse

//Priorytet taska wykonującego odczyt ADC - najwyższy dozwolony w FreeRTOS
const UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;


//Czasy [ms]
uint32_t czas_ustalenia_kanalu = 50;   //Odczekanie po przełączeniu kanału multiplexera
uint32_t okres_odczytu = 2000;         //Okres odczytu ADC
uint32_t okres_ota = 150;              //Okres obsługi OTA
uint32_t czas_reconnect_wifi = 5000;   //Odstęp między próbami ponownego połączenia z WiFi


//Handlery tasków
TaskHandle_t odczyt = NULL;
TaskHandle_t xOTAUpdateTaskHandle = NULL;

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

//Przeliczenie surowej wartości ADC na mV w Q16.16 z kalibracją eFuse.
//Prosta kalibracyjna: mV = coeff_a * raw / 2^16 + coeff_b, coeff_a jest już przeskalowany o 2^16,
//więc bez dzielenia zostaje część ułamkowa (esp_adc_cal_raw_to_voltage ją obcina).
int32_t adc_raw_na_mv_q16(uint16_t raw)
{
    return (int32_t)(adc_kalibracja.coeff_a * raw + (adc_kalibracja.coeff_b << Q_BITY));
}

void odczyt_adc_raw()
{
    uint32_t ile_pomiarow[ile_kanalow] = {0}; //Liczba wykonanych pomiarów na każdym kanale
    uint32_t suma_pomiarow = 0;

    // Etap 1: dla każdego kanału przełączenie, odczekanie na ustalenie stanów
    // i seria pomiarów one shot zapisywana do RAM
    for (uint8_t p_channel = 0; p_channel < ile_kanalow; p_channel++)
    {
        // Ustawienie pinów do wybrania odpowiedniego kanału
        digitalWrite(channel[0], (p_channel & 0b0001) >> 0);
        digitalWrite(channel[1], (p_channel & 0b0010) >> 1);
        digitalWrite(channel[2], (p_channel & 0b0100) >> 2);
        digitalWrite(channel[3], (p_channel & 0b1000) >> 3);

        vTaskDelay(pdMS_TO_TICKS(czas_ustalenia_kanalu)); // czas na ustalenie sie sygnalu

        for (int n = 0; n < ile_probek; n++)
        {
            probki_adc[p_channel][n] = analogRead(ADC_SIG);
            ile_pomiarow[p_channel]++;
        }
        suma_pomiarow += ile_pomiarow[p_channel];
    }

    // Etap 2: przeliczenie każdej zapisanej próbki na mV
    for (int k = 0; k < ile_kanalow; k++)
    {
        for (int n = 0; n < ile_probek; n++)
        {
            probki_mv_q16[k][n] = adc_raw_na_mv_q16(probki_adc[k][n]);
        }
    }

    Serial.printf("Odczytano pomiary z wszystkich kanalow, lacznie wykonano %lu pomiarow\n", suma_pomiarow);
    Serial.println();

    for (int i = 0; i < ile_kanalow; i++)
    {
        //Wypisanie Q16.16 bez floatów: część całkowita i dwa miejsca po przecinku
        int32_t q = probki_mv_q16[i][ile_probek - 1];
        int32_t calk = q >> Q_BITY;
        int32_t ulamek = ((q & ((1 << Q_BITY) - 1)) * 100) >> Q_BITY;
        Serial.printf("Odczyt z kanalu %d: ostatnia probka %ld.%02ld mV (pomiarow: %lu)\n", i, calk, ulamek, ile_pomiarow[i]);

        if (i == ile_kanalow - 1)
        {
            Serial.println();
        }
    }

}

void odczyt_danych(void *pvParameters){

    (void)pvParameters;
    TickType_t ostatnie_wybudzenie = xTaskGetTickCount();

    for(;;){
        odczyt_adc_raw();
        vTaskDelayUntil(&ostatnie_wybudzenie, pdMS_TO_TICKS(okres_odczytu));
    }
}


void setup(){


    Serial.begin(115200);
    pinMode(ADC_SIG, INPUT);
    pinMode(GPIO_reset,OUTPUT);
    digitalWrite(GPIO_reset,reset_stan);

    Serial.printf("Kanał: %d ustawiony jako Input \n", ADC_SIG);
    //Najwyższa dokładność sprzętowa: pełne 12 bitów, tłumienie tylko na pinie pomiarowym,
    //kalibracja fabryczna z eFuse do przeliczenia na mV
    analogReadResolution(12);
    analogSetPinAttenuation(ADC_SIG, (adc_attenuation_t)adc_tlumienie);
    esp_adc_cal_value_t zrodlo_kal = esp_adc_cal_characterize(ADC_UNIT_1, adc_tlumienie, ADC_WIDTH_BIT_12, 1100, &adc_kalibracja);
    Serial.printf("Kalibracja ADC: %s\n", zrodlo_kal == ESP_ADC_CAL_VAL_EFUSE_TP ? "eFuse Two Point" : "domyslna (brak eFuse)");
    //Kontrola: część całkowita Q16.16 musi się zgadzać z wynikiem biblioteki (różnica max 1 mV z zaokrąglenia)
    for (uint16_t raw = 0; raw <= 4095; raw += 1365){
        Serial.printf("raw %u: Q16.16 -> %ld mV, esp_adc_cal -> %lu mV\n", raw,
                      adc_raw_na_mv_q16(raw) >> Q_BITY, esp_adc_cal_raw_to_voltage(raw, &adc_kalibracja));
    }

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

    //Wyjścia dla S0-S3
    for(int i=0;i<4;i++){
        pinMode(channel[i], OUTPUT);
        Serial.printf("Kanał: %d ustawiony jako Output \n", channel[i]);
    }

    xTaskCreate(vOtaTask, "OTA", 2048, NULL, 8, &xOTAUpdateTaskHandle);
    xTaskCreate(odczyt_danych, "OdczytDanych", 4096, NULL, priorytet_odczytu, &odczyt);

}

void loop(){

}
