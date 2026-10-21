#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"
#include <WiFi.h>
#include <ArduinoOTA.h>
#include "secret.h"
#include "esp_adc_cal.h"

//#include "EspMQTTClient.h"


const int ile_kanalow = 16; //Liczba obsługiwanych kanałów ADC
const int ile_probek = 5010; //Liczba pomiarów one shot na kanał (filtrowane FIR)
float dzielnik = 2; //Zastosowany dzielnik napięcia na wejściu do esp32

//Bufor w RAM na surowe próbki z wszystkich kanałów (surowe wartości ADC 0-4095)
static uint16_t probki_adc[ile_kanalow][ile_probek];

//Ustawienia sprzętowe ADC
const adc_atten_t adc_tlumienie = ADC_ATTEN_DB_12; //(dawniej ADC_ATTEN_DB_11) //Tłumienie: mniejsze = dokładniej, ale węższy zakres
esp_adc_cal_characteristics_t adc_kalibracja;     //Charakterystyka z kalibracji zapisanej w eFuse

//Priorytet tasków wykonujących odczyt ADC - najwyższy dozwolony w FreeRTOS
const UBaseType_t priorytet_odczytu = configMAX_PRIORITIES - 1;
//Mutex chroniący multiplexer i bufor próbek (odczyt wywoływany z dwóch tasków)
SemaphoreHandle_t adc_mutex = NULL;

//Filtr FIR dolnoprzepustowy (okno Hamminga), wzmocnienie DC = 1
const int fir_rzad = 5010;        //Liczba współczynników filtru (nieparzysta, <= ile_probek)
float fir_odciecie = 0.02;       //Częstotliwość odcięcia jako ułamek częstotliwości próbkowania (0 - 0.5)
float fir_wsp[fir_rzad];         //Współczynniki filtru, liczone w setup()


int ADC_SIG = 0; //Pin od odczytów z multiplexera ADC
int channel[4] = {21,7,6,5}; //c0-c3 ustawianie kanałów do oczytu
int GPIO_reset = 10;

//Czasy [ms]
uint32_t czas_ustalenia_kanalu = 50;   //Odczekanie po przełączeniu kanału multiplexera
uint32_t czas_wylaczenia_ladowarek = 50; //Odczekanie na wyłączenie ładowarek przed pomiarem akumulatorów
uint32_t okres_odczytu = 2000;          //Okres timera wyzwalającego odczyt ADC
uint32_t okres_ota = 150;              //Okres obsługi OTA / telnet
uint32_t czas_reconnect_wifi = 5000;   //Odstęp między próbami ponownego połączenia z WiFi


//Handlery tasków
TaskHandle_t odczyt = NULL;
TaskHandle_t volt = NULL;
TaskHandle_t amper = NULL;
TaskHandle_t battery = NULL;

//Handeler kolejki
QueueHandle_t queue12 = NULL;
QueueHandle_t queue23 = NULL;

//Hendler ota
TaskHandle_t xOTAUpdateTaskHandle = NULL;

//Logger dublujący wyjście na Serial (USB) i na podłączonego klienta telnet
class TelnetLogger : public Print {
public:
    void begin(uint16_t port = 23) {
        server = new WiFiServer(port);
        server->begin();
        server->setNoDelay(true);
    }

    void poll() {
        if (!server) return;
        if (server->hasClient()) {
            WiFiClient newClient = server->available();
            if (client && client.connected()) {
                client.stop();
            }
            client = newClient;
        }
    }

    size_t write(uint8_t c) override {
        Serial.write(c);
        writeTelnet(c);
        return 1;
    }

    size_t write(const uint8_t *buffer, size_t size) override {
        Serial.write(buffer, size);
        for (size_t i = 0; i < size; i++) {
            writeTelnet(buffer[i]);
        }
        return size;
    }

private:
    WiFiServer* server = nullptr;
    WiFiClient client;
    bool lastWasCR = false;

    // Telnet oczekuje CRLF na końcu linii - printf() u nas wysyła samo "\n",
    // co bez tego dopisania CR daje "schodkowy" układ tekstu w kliencie.
    void writeTelnet(uint8_t c) {
        if (!client || !client.connected()) return;
        if (c == '\n' && !lastWasCR) {
            client.write('\r');
        }
        client.write(c);
        lastWasCR = (c == '\r');
    }
};

TelnetLogger logger;


//Handler timera
TimerHandle_t myTimer;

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
        logger.poll();
        vTaskDelay(pdMS_TO_TICKS(okres_ota));
    }
}


void TimerCallback(TimerHandle_t xTimer)
{
    xTaskNotifyGive(odczyt);
}

//Wyznaczenie współczynników filtru FIR metodą okienkowanego sinc
void fir_init()
{
    const int srodek = (fir_rzad - 1) / 2;
    float suma = 0;

    for (int i = 0; i < fir_rzad; i++)
    {
        int m = i - srodek;
        float h = (m == 0) ? 2.0f * fir_odciecie
                           : sinf(2.0f * PI * fir_odciecie * m) / (PI * m);
        float okno = 0.54f - 0.46f * cosf(2.0f * PI * i / (fir_rzad - 1));
        fir_wsp[i] = h * okno;
        suma += fir_wsp[i];
    }

    // Normalizacja, żeby wzmocnienie dla składowej stałej wynosiło 1
    for (int i = 0; i < fir_rzad; i++)
    {
        fir_wsp[i] /= suma;
    }
}

//Przeliczenie przefiltrowanej (ułamkowej) wartości surowej na mV z kalibracją eFuse.
//Interpolacja między sąsiednimi kodami ADC zachowuje rozdzielczość uzyskaną z filtracji.
float adc_raw_na_mv(float raw)
{
    if (raw < 0) raw = 0;
    if (raw > 4095) raw = 4095;
    uint32_t dol = (uint32_t)raw;
    uint32_t gora = (dol < 4095) ? dol + 1 : dol;
    float mv_dol = esp_adc_cal_raw_to_voltage(dol, &adc_kalibracja);
    float mv_gora = esp_adc_cal_raw_to_voltage(gora, &adc_kalibracja);
    return mv_dol + (raw - dol) * (mv_gora - mv_dol);
}

void odczyt_adc_raw(float *dane)
{
    xSemaphoreTake(adc_mutex, portMAX_DELAY);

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

    // Etap 2: filtr FIR na zapisanych próbkach - wynikiem jest wyjście filtru
    // dla ostatniej próbki (splot z ostatnimi fir_rzad próbkami)
    for (int k = 0; k < ile_kanalow; k++)
    {
        float y = 0;
        for (int i = 0; i < fir_rzad; i++)
        {
            y += fir_wsp[i] * probki_adc[k][ile_probek - 1 - i];
        }
        dane[k] = adc_raw_na_mv(y);// * dzielnik;
    }

    xSemaphoreGive(adc_mutex);

    logger.printf("Odczytano pomiary z wszystkich kanalow, lacznie wykonano %lu pomiarow\n", suma_pomiarow);
    logger.println();

    for (int i = 0; i < ile_kanalow; i++)
    {
        logger.printf("Odczyt z kanalu %d: %.2f (pomiarow: %lu)\n", i, dane[i], ile_pomiarow[i]);

        if (i == ile_kanalow - 1)
        {
            logger.println();
        }
    }

}

void odczyt_danych(void *pvParameters){

    (void)pvParameters;
    float tab_odczyt_adc[ile_kanalow] = {0};
   
    for(;;){

            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            odczyt_adc_raw(tab_odczyt_adc);
            
            if(xQueueSend(queue12, tab_odczyt_adc, portMAX_DELAY) != pdPASS){
                logger.println("Blad wysylania do kolejki napięć");
            }
            else{
                logger.println("Wysłano dane do kolejki taska z napięcia \n");
            }     
        }
    }

void pomiar_napiecia(void *paramter){
    (void)paramter;


    size_t roz_tab = (size_t) ile_kanalow / 2;
    float tab_receive[ile_kanalow];
    float tab_napiecia[roz_tab];

    for(;;){

        
        if(xQueueReceive(queue12, tab_receive,  portMAX_DELAY)==pdPASS){

            for (int i = 0; i < (int)roz_tab; i++){

                    tab_napiecia[i] = tab_receive[1 + i * 2];

                    logger.printf("Napiecie na ogniwie  %d rowna sie %.2f \n", i+1, tab_napiecia[i]);

                    if (i == (ile_kanalow / 2) - 1){
                        logger.print("\n");
                    }
                } 

            if (xQueueSend(queue23, tab_receive, portMAX_DELAY) != pdPASS){
                    logger.println("Blad wysylania do kolejki nateżeń \n ");
            }
            else{
                logger.println("Wysyłanie do kolejki nateżeń \n ");
            } 
        }
        else logger.println("Błąd otrzymanych danych z adc");
    } 

    

}

void pomiar_natezenia(void *parametr){

    (void) parametr; 

    float tab_receive[size_t(ile_kanalow)];
    float tab_natezen[size_t(ile_kanalow)/(size_t)2];
    float sumaryczny_prad = 0;

    for(;;){

        if (xQueueReceive(queue23, tab_receive, portMAX_DELAY) != pdPASS){
            logger.println("Blad odbioru danych z kolejki natezen");
        }
        else logger.println("Odebrano dane przesłane z funkcji napięć \n");

        for (int i = 0; i < ile_kanalow/2; i++){

            tab_natezen[i] = tab_receive[i*2];

            logger.printf("Natezenie na ogniwie  %d rowna sie %.2f \n",i+1, tab_natezen[i]);
            sumaryczny_prad += tab_natezen[i];
            if(i == (ile_kanalow/2)-1){
                logger.print("\n");
            } 
        }
        logger.printf("Sumaryczny pobor pradu z wszystkich ogniw wynosi: %.2f mA \n", sumaryczny_prad);
        logger.print("\n");
        sumaryczny_prad = 0;

    }
}


void napiecie_battery(void *pvParam){
    (void)pvParam;
    
    float pomiary[ile_kanalow] = {0};
    float i_batery[ile_kanalow/2] = {0};


    for(;;){

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        logger.println("Otrzymano polecenie odczytu napiecia na akumulatorach");

        //reset_stan = false;
        vTaskDelay(pdMS_TO_TICKS(czas_wylaczenia_ladowarek)); // Czas na wyłączenie w 100% ładowarek
        odczyt_adc_raw(pomiary);

        for(int i = 0; i < ile_kanalow / 2; i++){

            i_batery[i] = pomiary[1 + i*2];
            logger.printf("Napiecie na baterii [%d]: %.2f mV\n", i, i_batery[i]);
        }
        //reset_stan = true;
    }
}








void setup(){


    Serial.begin(115200);
    pinMode(ADC_SIG, INPUT);
    pinMode(GPIO_reset,OUTPUT);
    digitalWrite(GPIO_reset,reset_stan);

    logger.printf("Kanał: %d ustawiony jako Input \n", ADC_SIG);
    //Najwyższa dokładność sprzętowa: pełne 12 bitów, tłumienie tylko na pinie pomiarowym,
    //kalibracja fabryczna z eFuse do przeliczenia na mV
    analogReadResolution(12);
    analogSetPinAttenuation(ADC_SIG, (adc_attenuation_t)adc_tlumienie);
    esp_adc_cal_value_t zrodlo_kal = esp_adc_cal_characterize(ADC_UNIT_1, adc_tlumienie, ADC_WIDTH_BIT_12, 1100, &adc_kalibracja);
    logger.printf("Kalibracja ADC: %s\n", zrodlo_kal == ESP_ADC_CAL_VAL_EFUSE_TP ? "eFuse Two Point" : "domyslna (brak eFuse)");

    IPAddress local_IP(192, 168, 1, 15);
    IPAddress gateway(192, 168, 1, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.config(local_IP, gateway, subnet);
    WiFi.begin(WIFI_name, WIFI_pass);
    ReconnetTime = millis();
    logger.print("IP address: ");
    logger.println(WiFi.localIP());
    

    //Metoda od ArduinoOTA do obsługi OTA (Over-the-Air) aktualizacji
    ArduinoOTA.setHostname("Smart_charger");
    ArduinoOTA.begin();

    //Start serwera telnet (podgląd logów zdalnie: telnet <IP> 23)
    logger.begin();

    //Ustawienia do mqtt
    // client.enableDebuggingMessages();
    // client.enableHTTPWebUpdater();
    // client.enableOTA();
    // client.enableLastWillMessage("TestClient/lastwill", "I am going offline");

    //Wyjścia dla S0-S3
    for(int i=0;i<4;i++){
        pinMode(channel[i], OUTPUT);
        logger.printf("Kanał: %d ustawiony jako Output \n", channel[i]);
    }

    adc_mutex = xSemaphoreCreateMutex();
    fir_init();

    //Tworzenie Kolejki
    queue12 = xQueueCreate(5, sizeof(float) * ile_kanalow);
    queue23 = xQueueCreate(5, sizeof(float) * ile_kanalow);

    myTimer = xTimerCreate(
        "Timer1",
        pdMS_TO_TICKS(okres_odczytu),
        pdTRUE,
        NULL,
        TimerCallback
    );

    if (myTimer != NULL) {
    xTimerStart(myTimer, 0);
}

    xTaskCreate(vOtaTask, "OTA", 2048, NULL, 8, &xOTAUpdateTaskHandle);
    xTaskCreate(odczyt_danych,    "OdczytDanych", 4096, NULL, priorytet_odczytu, &odczyt);
    xTaskCreate(pomiar_napiecia,  "PomiarNapiecia", 4096, NULL, 2, &volt);
    xTaskCreate(pomiar_natezenia, "PomiarNatezenia", 4096, NULL, 2, &amper);
    xTaskCreate(napiecie_battery, "Odczyt napięcie z akumulatorów", 4096, NULL, 3, &battery);

   

}

//Funckja od ustawienia temtów mqtt
// void onConnectionEstablished(){
//   // Subskrypcja tematu od odczytania napięcia na akumulatorach
//     client.subscribe(TEMAT_Battery_voltage, [](const String & payload) {
//     logger.print("Odebrano temat: ");
//     logger.println(payload);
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
   //reset(GPIO_reset, reset_stan);


}