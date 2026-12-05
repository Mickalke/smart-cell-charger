#include <WiFi.h>
#include <WebServer.h>

#include "config.h"
#include "server_task.h"
#include "stan.h"
#include "filtry.h"
#include "odczyt_adc.h"
#include "przekaznik.h"
#include "szacowanie.h"
#include "strona.h"

WebServer server(80);

namespace{

const char *nazwa_filtru(){
    switch (rodzaj_filtru.load()){
        case Filtr::FIR:     return "FIR";
        case Filtr::SREDNIA: return "średnia";
        default:             return "mediana";
    }
}

char json[1800];

int zbuduj_json(){
    const StanLadowarki s = stan_pobierz();
    const uint32_t teraz = millis();
    const bool pomiary_swieze = s.ma_wyniki && teraz - s.wyniki_ts <= waznosc_pomiarow_ms;
    const bool imu_swieze = s.ma_imu && teraz - s.imu_ts <= waznosc_imu_ms;
    const bool przekaznik = przekaznik_zalaczony();

    const ParametryLadowania par = {
        pojemnosc_ogniwa_mah, prad_zadany_ma, prog_pradu_ladowania_ma,
        napiecie_cv_mv, napiecie_pelne_mv, soc_poczatek_cv, tau_cv_min,
    };

    const DaneImu &d = s.imu;
    int n = snprintf(json, sizeof(json),
        "{\"up\":%lu,\"meas\":%d,\"relay\":%d,\"manual\":%d,\"filtr\":\"%s\",\"rssi\":%d,\"limit\":%.0f,"
        "\"imu\":{\"ok\":%d,\"fresh\":%d,\"przew\":%d,\"gor\":%d,\"roll\":%.1f,\"pitch\":%.1f,\"tilt\":%.1f,"
        "\"temp\":%.1f,\"ax\":%.2f,\"ay\":%.2f,\"az\":%.2f},\"cells\":[",
        (unsigned long)(teraz / 1000), (int)pomiary_swieze, (int)przekaznik,
        (int)przekaznik_wylacz_reczne.load(), nazwa_filtru(), (int)WiFi.RSSI(), max_kat_przechylu,
        (int)imu_ok.load(), (int)imu_swieze, (int)imu_przewrocona.load(), (int)imu_przegrzana.load(),
        d.roll, d.pitch, d.przechyl, d.temperatura, d.ax, d.ay, d.az);

    for (int i = 0; i < ile_ogniw; i++){
        float u = 0, prad = 0;
        bool brak = true;
        if (s.ma_wyniki){
            u = s.wyniki.mv[i] / (float)Q_ONE;
            prad = prad_z_napiecia(s.wyniki.mv[kanal_pradu_0 + i] / (float)Q_ONE, mA_na_wolt);
            if (prad < 0) prad = 0;
            brak = s.wyniki.brak_ogniwa[i];
        }
        const OcenaOgniwa o = ocen_ogniwo(u, prad, brak, przekaznik, par);
        n += snprintf(json + n, sizeof(json) - n,
                      "%s{\"v\":%.1f,\"i\":%.0f,\"s\":%d,\"soc\":%.0f,\"eta\":%.0f}",
                      i ? "," : "", u, prad, (int)o.stan, o.soc, o.eta_s);
        if (n >= (int)sizeof(json)) break;
    }
    if (n < (int)sizeof(json) - 3) n += snprintf(json + n, sizeof(json) - n, "]}");
    return n;
}

void handleRoot(){ server.send(200, "text/html; charset=utf-8", STRONA_HTML); }

void handleApi(){
    zbuduj_json();
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

//POST /przekaznik, stan=on|off. Ta sama flaga co komenda "przekaznik" w konsoli i MQTT,
//więc blokada od IMU dalej działa: "on" tylko zdejmuje ręczne wyłączenie.
void handlePrzekaznik(){
    const String stan = server.arg("stan");
    if (stan == "on") przekaznik_wylacz_reczne = false;
    else if (stan == "off") przekaznik_wylacz_reczne = true;
    else { server.send(400, "text/plain", "stan=on|off"); return; }

    Serial.printf("Przekaznik recznie (strona): %s\n", przekaznik_wylacz_reczne ? "wylaczony" : "wlaczony");
    handleApi();
}

//POST /filtr, typ=fir|srednia|mediana (te same nazwy co w MQTT). Nowy filtr działa od następnego cyklu pomiaru.
void handleFiltr(){
    const String typ = server.arg("typ");
    if (typ == "fir") rodzaj_filtru = Filtr::FIR;
    else if (typ == "srednia") rodzaj_filtru = Filtr::SREDNIA;
    else if (typ == "mediana") rodzaj_filtru = Filtr::MEDIANA;
    else { server.send(400, "text/plain", "typ=fir|srednia|mediana"); return; }

    Serial.printf("Filtr (strona): %s\n", nazwa_filtru());
    handleApi();
}

//POST /restart: najpierw odpowiedź, żeby przeglądarka nie czekała na timeout, potem restart
void handleRestart(){
    server.send(200, "text/plain", "restart");
    Serial.println("Restart ze strony");
    vTaskDelay(pdMS_TO_TICKS(200)); //Czas na wysłanie odpowiedzi
    ESP.restart();
}

void serverTask(void* param){
    for (;;){
        server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

}

bool startServer(){
    server.on("/", handleRoot);
    server.on("/api", handleApi);
    server.on("/przekaznik", HTTP_POST, handlePrzekaznik);
    server.on("/filtr", HTTP_POST, handleFiltr);
    server.on("/restart", HTTP_POST, handleRestart);
    server.begin();
    xTaskCreate(serverTask, "server", 6144, nullptr, 10, nullptr);
    return true;
}