#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include <math.h>
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

#include "config.h"
#include "odczyt_adc.h"

//Handlery
TaskHandle_t odczyt = NULL;
SemaphoreHandle_t mutex_adc = NULL;
static TimerHandle_t timer_odczytu = NULL;

//Własna kalibracja: prosta a*kod+b z eFuse + LUT kod -> mV (uint16_t: 4096 x 2 B = 8 KB)
constexpr int ADC_MAX = 4095;
static uint16_t adc_lut_mv[ADC_MAX + 1];

constexpr int MV_MIN = 150;
constexpr int MV_MAX = 2000;


static void adc_kalibracja_init(){
    adc_unit_t jednostka;
    adc_channel_t kanal;
    adc_oneshot_io_to_channel(ADC_SIG, &jednostka, &kanal);

    adc_cali_curve_fitting_config_t config = {
        .unit_id = jednostka,
        .chan = kanal,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    adc_cali_handle_t kalibracja;
    adc_cali_create_scheme_curve_fitting(&config, &kalibracja);

    //Najmniejsze kwadraty: sumy po punktach (kod, mV)
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int n = 0;
    for (int kod = 0; kod <= ADC_MAX; kod++) {
        int mv = 0;
        adc_cali_raw_to_voltage(kalibracja, kod, &mv);
        if (mv < MV_MIN || mv > MV_MAX) continue;
        sx += kod;  sy += mv;  sxx += (double)kod * kod;  sxy += (double)kod * mv;
        n++;
    }
    adc_cali_delete_scheme_curve_fitting(kalibracja);

    float a = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    float b = (sy - a * sx) / n;
    Serial.printf("Kalibracja ADC: a=%.5f mV/kod, b=%.2f mV\n", a, b);

    for (int kod = 0; kod <= ADC_MAX; kod++) {
        long mv = lroundf(a * kod + b);
        adc_lut_mv[kod] = (uint16_t)(mv < 0 ? 0 : mv); //Ujemne b przy kodzie 0 -> 0 mV
    }
}

//Czyta wszystkie kanały multipleksera i wysyła całą serię do kolejki jako jedną paczkę (mV)
static void odczyt_adc_raw(){
    static PaczkaProbek paczka; 
    xSemaphoreTake(mutex_adc, portMAX_DELAY);
    paczka.start_ms = millis();
    for (uint8_t kanal = 0; kanal < ile_kanalow; kanal++){
        //Wybór kanału na multiplekserze (z uwzględnieniem mapowania C8-C15/C0-C7 i negacji N-MOSFET)
        const uint8_t adr = adres_mux_esp(kanal);
        digitalWrite(channel[0], (adr & 0b0001) >> 0);
        digitalWrite(channel[1], (adr & 0b0010) >> 1);
        digitalWrite(channel[2], (adr & 0b0100) >> 2);
        digitalWrite(channel[3], (adr & 0b1000) >> 3);

        //Czekamy aż napięcie po przełączeniu się ustabilizuje
        vTaskDelay(pdMS_TO_TICKS(czas_ustalenia_kanalu));

        //analogRead() -> kod ADC -> mV z LUT
        for (int i = 0; i < ile_probek; i++) {
            //uint16_t kod = analogRead(ADC_SIG);
            //if (kod > ADC_MAX) kod = ADC_MAX;
            //paczka[kanal][i] = adc_lut_mv[kod];


            paczka.probki[kanal][i] = (uint16_t)analogReadMilliVolts(ADC_SIG);
        }
    }

    paczka.koniec_ms = millis();

    xSemaphoreGive(mutex_adc);

    xQueueSend(QueueRawData, &paczka, portMAX_DELAY);
}

static void odczyt_danych(void *pvParameters){

    (void)pvParameters;

    for(;;){
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        odczyt_adc_raw();
    }
}

//Timer wywołujący odczyt ADC
static void TimerCallback(TimerHandle_t xTimer){
    xTaskNotifyGive(odczyt);
}



//Konfiguracja pinów i ADC, kalibracja, uruchomienie taska i timera odczytu
void odczyt_adc_start(){
    pinMode(ADC_SIG, INPUT);
    Serial.printf("Kanał: %d ustawiony jako Input \n", ADC_SIG);

    analogReadResolution(12);
    analogSetPinAttenuation(ADC_SIG, ADC_11db);
    adc_kalibracja_init();

    //Wyjścia dla S0-S3
    for(int i=0;i<4;i++){
        pinMode(channel[i], OUTPUT);
        Serial.printf("Kanał: %d ustawiony jako Output \n", channel[i]);
    }

    mutex_adc = xSemaphoreCreateMutex();

    //Najpierw task, potem timer - timer nie może budzić taska, który jeszcze nie istnieje
    xTaskCreate(odczyt_danych, "OdczytDanych", 8128, NULL, priorytet_odczytu, &odczyt);

    timer_odczytu = xTimerCreate(
        "TimerOdczytu",
        pdMS_TO_TICKS(okres_odczytu),
        pdTRUE,
        NULL,
        TimerCallback
    );

    if (timer_odczytu != NULL) {
        xTimerStart(timer_odczytu, 0);
    }
}
