#include <Arduino.h>
#include <Preferences.h>
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"
#include "przekaznik.h"
#include "ladowanie.h"

#include "charge_config.h"
#include "charge_manager.h"


static_assert(ile_ogniw == charge::kSlotCount, "ChargeLogic liczy tyle gniazd, ile jest ogniw w config.h");

TaskHandle_t ladowanie = NULL;
std::atomic<bool> ladowanie_odetnij{false};
std::atomic<bool> ladowanie_proba{false};

static charge::ChargeManager manager;
static const charge::ChargeConfig cfg{};
static charge::ChargerSummary podsumowanie;
static SemaphoreHandle_t mutex_podsumowania = NULL;
static std::atomic<uint32_t> maska_kasowania{0};

//Liczniki gniazd (zakończone ładowania, ładunek, cykle) w NVS, żeby przetrwały restart
constexpr const char *przestrzen_nvs = "charge";


static void klucz_gniazda(int gniazdo, char *klucz, size_t dlugosc){
    snprintf(klucz, dlugosc, "slot%d", gniazdo);
}

static void wczytaj_liczniki(){
    Preferences prefs;
    prefs.begin(przestrzen_nvs, true);
    for (int i = 0; i < ile_ogniw; i++){
        char klucz[8];
        klucz_gniazda(i, klucz, sizeof(klucz));
        charge::SlotCounters c;
        if (prefs.getBytes(klucz, &c, sizeof(c)) == sizeof(c)) manager.set_counters(i, c);
    }
    prefs.end();
}

static void zapisz_liczniki(){
    Preferences prefs;
    prefs.begin(przestrzen_nvs, false);
    for (int i = 0; i < ile_ogniw; i++){
        char klucz[8];
        klucz_gniazda(i, klucz, sizeof(klucz));
        const charge::SlotCounters c = manager.counters(i);
        prefs.putBytes(klucz, &c, sizeof(c));
    }
    prefs.end();
}

static uint32_t suma_zakonczonych(){
    uint32_t n = 0;
    for (int i = 0; i < ile_ogniw; i++) n += manager.counters(i).completed_charges;
    return n;
}


//Wyniki filtru (mV w Q8, kanały 0-7 napięcie, 8-15 prąd) -> ramka dla ChargeLogic (V, A).
//Zwraca false, gdy seria nie pasuje do obecnego stanu przekaźnika: zaczęła się przed jego
//przełączeniem albo zanim napięcia zdążyły się ustalić.
static bool ramka_z_wynikow(const WynikiFiltru &w, charge::MeasurementFrame &ramka){
    uint32_t zmiana_ms;
    const bool zasilanie = przekaznik_stan(zmiana_ms);
    const uint32_t margines = zasilanie ? czas_ustalenia_po_zalaczeniu : czas_ustalenia_po_rozwarciu;
    if ((int32_t)(w.start_ms - zmiana_ms) < (int32_t)margines) return false;

    ramka.timestamp_ms = w.koniec_ms;
    ramka.chargers_powered = zasilanie;
    for (int i = 0; i < ile_ogniw; i++){
        charge::SlotSample &probka = ramka.slot[i];
        const float u_prog = w.mv[kanal_pradu_0 + i] / (float)Q_ONE / 1000.0f; //[V] na pinie PROG
        probka.voltage_v = w.mv[i] / (float)Q_ONE / 1000.0f;                   //Już po dzielniku
        //Filtr wykrył puste gniazdo po oscylacjach TP4056: prąd z takiego kanału to szum
        probka.current_a = w.brak_ogniwa[i] ? 0.0f : charge::prog_voltage_to_current(u_prog, cfg);
        probka.valid = true;
    }
    return true;
}


static void ladowanie_task(void *pvParameters){
    (void)pvParameters;
    static WynikiFiltru wyniki;

    wczytaj_liczniki();
    uint32_t zapisane_zakonczone = suma_zakonczonych();
    uint32_t ostatni_zapis = millis();

    for(;;){
        //Budzi nas nowa seria pomiarów (co ok. 1,2 s), a bez niej okres_ladowania
        const bool nowe = xQueueReceive(QueueLadowanie, &wyniki, pdMS_TO_TICKS(okres_ladowania)) == pdTRUE;

        const uint32_t kasuj = maska_kasowania.exchange(0);
        for (int i = 0; i < ile_ogniw; i++){
            if (kasuj & (1u << i)) manager.reset_error(i);
        }

        charge::MeasurementFrame ramka;
        if (nowe && ramka_z_wynikow(wyniki, ramka)) manager.update(ramka);

        const charge::ChargerSummary s = manager.summary();
        xSemaphoreTake(mutex_podsumowania, portMAX_DELAY);
        podsumowanie = s;
        xSemaphoreGive(mutex_podsumowania);
        ladowanie_odetnij = s.request_power_cut;
        ladowanie_proba = s.request_presence_probe;

        //Zapis po każdym zakończonym ładowaniu, a ładunek i cykle co okres_zapisu_licznikow
        const uint32_t zakonczone = suma_zakonczonych();
        const uint32_t teraz = millis();
        if (zakonczone != zapisane_zakonczone || teraz - ostatni_zapis >= okres_zapisu_licznikow){
            zapisz_liczniki();
            zapisane_zakonczone = zakonczone;
            ostatni_zapis = teraz;
        }
    }
}


void ladowanie_start(){
    mutex_podsumowania = xSemaphoreCreateMutex();
    xTaskCreate(ladowanie_task, "Ladowanie", 4096, NULL, priorytet_ladowania, &ladowanie);
}

charge::ChargerSummary ladowanie_podsumowanie(){
    charge::ChargerSummary kopia;
    if (mutex_podsumowania == NULL) return kopia;
    xSemaphoreTake(mutex_podsumowania, portMAX_DELAY);
    kopia = podsumowanie;
    xSemaphoreGive(mutex_podsumowania);
    return kopia;
}

void ladowanie_kasuj_blad(int gniazdo){
    if (gniazdo >= 0 && gniazdo < ile_ogniw) maska_kasowania.fetch_or(1u << gniazdo);
}

static const char *powod_restartu(){
    switch (esp_reset_reason()){
        case ESP_RST_POWERON:   return "wlaczenie zasilania";
        case ESP_RST_SW:        return "programowy";
        case ESP_RST_PANIC:     return "PANIC (blad programu)";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:       return "WATCHDOG";
        case ESP_RST_BROWNOUT:  return "BROWNOUT (spadek zasilania)";
        case ESP_RST_USB:       return "USB";
        case ESP_RST_EXT:       return "pin EN";
        default:                return "inny";
    }
}

void ladowanie_wypisz(){
    const charge::ChargerSummary s = ladowanie_podsumowanie();
    Serial.printf("Czas od startu: %lu s, powod restartu: %s\n", (unsigned long)(millis() / 1000), powod_restartu());
    Serial.printf("Ogniwa: %d, laduje: %d, alarm: %s, przekaznik: %s%s\n", s.cells_present, s.cells_charging,
                  s.alarm ? "TAK" : "nie", przekaznik_zalaczony() ? "zalaczony" : "rozwarty",
                  przekaznik_wylacz_reczne.load() ? " (recznie wylaczony: \"przekaznik on\" wlacza)" : "");
    for (int i = 0; i < ile_ogniw; i++){
        const charge::SlotStatus &g = s.slot[i];
        Serial.printf("  %d  %-9s %-17s %.3f V  %.3f A  SoC %5.1f%%  %6.0f mAh  poj %5.0f mAh  %6lus  do pelna %6lds  ladowan %lu\n",
                      i + 1, charge::to_string(g.state), charge::to_string(g.error), g.voltage_v, g.current_a,
                      g.soc_percent, g.charged_mah, g.capacity_mah, (unsigned long)g.charge_time_s,
                      (long)g.time_to_full_s, (unsigned long)g.completed_charges);
    }
    Serial.println();
}
