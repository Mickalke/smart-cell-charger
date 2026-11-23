#include <Arduino.h>
#include <algorithm>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"


TaskHandle_t filtr = NULL;
std::atomic<Filtr> rodzaj_filtru{domyslny_filtr};
std::atomic<float> prog_odchylenia{domyslny_prog_odchylenia};



//Współczynniki w Q15
constexpr int FIR_FRAC = 15;
static const int16_t fir_wsp[FIR_N] = {
       33,    34,    35,    31,    21,     0,   -35,   -84,
     -145,  -213,  -276,  -321,  -331,  -290,  -183,     0,
      263,   601,  1002,  1444,  1898,  2333,  2715,  3013,
     3203,  3272,  3203,  3013,  2715,  2333,  1898,  1444,
     1002,   601,   263,     0,  -183,  -290,  -331,  -321,
     -276,  -213,  -145,   -84,   -35,     0,    21,    31,
       35,    34,    33
};



//Próbki w całych mV, wynik w mV Q8
static int32_t oblicz_fir(const uint16_t *probki){
    constexpr int n = ile_probek - 1;

    //mV (Q0) * współczynnik (Q15) -> Q15; int64, bo dla pełnego zakresu uint16_t suma przekracza int32
    int64_t y = 0;
    for (int k = 0; k < FIR_N; k++){
        y = y + (int32_t)fir_wsp[k] * probki[n - k];
    }

    constexpr int przesuniecie = FIR_FRAC - Q_FRAC;
    return (int32_t)((y + (1 << (przesuniecie - 1))) >> przesuniecie);
}


static int32_t oblicz_srednia(const uint16_t *probki){
    constexpr int n = ile_probek - ile_probek_bledu;
    uint64_t suma = 0;
    for (int i = ile_probek_bledu; i < ile_probek; i++){
        suma = suma + probki[i];
    }
    return (int32_t)(((suma << Q_FRAC) + n / 2) / n);
}


static int32_t oblicz_mediane(const uint16_t *probki){
    constexpr int n = ile_probek - ile_probek_bledu;
    uint16_t kopia[n];
    memcpy(kopia, probki + ile_probek_bledu, sizeof(kopia));

    uint16_t *srodek = kopia + n / 2;
    std::nth_element(kopia, srodek, kopia + n);
    int32_t gorna = *srodek;

    if (n % 2) return gorna << Q_FRAC;

    int32_t dolna = *std::max_element(kopia, srodek);
    return ((dolna + gorna) << Q_FRAC) / 2;
}


static int32_t filtruj(const uint16_t *probki, Filtr typ){
    if (typ == Filtr::SREDNIA) return oblicz_srednia(probki);
    if (typ == Filtr::MEDIANA) return oblicz_mediane(probki);
    return oblicz_fir(probki);
}


//Odchylenie standardowe i wartość międzyszczytowa surowych próbek (bez próbek po przełączeniu kanału)
//Odchylenie to pierwiastek z energii widma bez składowej stałej (Parseval), więc mierzy "ile jest zmiennego"
static void statystyki(const uint16_t *probki, float &odchylenie, float &p2p){
    constexpr int n = ile_probek - ile_probek_bledu;
    int64_t s = 0, ss = 0;
    uint16_t mn = 0xFFFF, mx = 0;
    for (int i = ile_probek_bledu; i < ile_probek; i++){
        int32_t x = probki[i];
        s += x;
        ss += x * x;
        if (probki[i] < mn) mn = probki[i];
        if (probki[i] > mx) mx = probki[i];
    }
    int64_t licznik = n * ss - s * s; //n^2 * wariancja
    odchylenie = licznik > 0 ? sqrtf((float)licznik) / n : 0.0f;
    p2p = mx - mn;
}


constexpr int DZIELNIK_FRAC = 8;
static int32_t oblicz_dzielnik(uint32_t r_gora, uint32_t r_dol){
    return (int32_t)((((uint64_t)(r_gora + r_dol) << DZIELNIK_FRAC) + r_dol / 2) / r_dol);
}


void filtr_fir(void *pvParameters){

    (void)pvParameters;
    static PaczkaProbek paczka;
    static WynikiFiltru wyniki;
    static bool brak[ile_ogniw] = {};
    static int licznik[ile_ogniw] = {};

    static int32_t dzielnik[ile_ogniw];
    for (int i = 0; i < ile_ogniw; i++){
        dzielnik[i] = oblicz_dzielnik(dzielniki[i].r_gora, dzielniki[i].r_dol);
    }

    for(;;){

        if (xQueueReceive(QueueRawData, &paczka, portMAX_DELAY) != pdTRUE) continue;

        wyniki.start_ms = paczka.start_ms;
        wyniki.koniec_ms = paczka.koniec_ms;

        Filtr typ = rodzaj_filtru.load();

        const float prog = prog_odchylenia.load();

        for (int kanal = 0; kanal < kanal_pradu_0; kanal++){
            int32_t u = filtruj(paczka.probki[kanal], typ);
            wyniki.mv[kanal] = (u * dzielnik[kanal] + (1 << (DZIELNIK_FRAC - 1))) >> DZIELNIK_FRAC;

            float odch, p2p;
            statystyki(paczka.probki[kanal], odch, p2p);
            const float skala = dzielnik[kanal] / (float)(1 << DZIELNIK_FRAC);
            wyniki.odchylenie[kanal] = odch * skala;
            wyniki.miedzyszczytowa[kanal] = p2p * skala;

            //Histereza: stan zmienia się dopiero po kilku pomiarach z rzędu
            if (prog <= 0.0f){
                brak[kanal] = false;
                licznik[kanal] = 0;
            } else {
                const bool ponad = wyniki.odchylenie[kanal] > prog;
                if (ponad != brak[kanal]){
                    if (++licznik[kanal] >= (ponad ? ile_pomiarow_brak : ile_pomiarow_jest)){
                        brak[kanal] = ponad;
                        licznik[kanal] = 0;
                    }
                } else {
                    licznik[kanal] = 0;
                }
            }
            wyniki.brak_ogniwa[kanal] = brak[kanal];
            if (brak[kanal]) wyniki.mv[kanal] = 0;
        }
        for (int kanal = kanal_pradu_0; kanal < ile_kanalow; kanal++){
            wyniki.mv[kanal] = filtruj(paczka.probki[kanal], typ);
            statystyki(paczka.probki[kanal], wyniki.odchylenie[kanal], wyniki.miedzyszczytowa[kanal]);
        }

        xQueueSend(QueueFilteredData, &wyniki, 0);
        xQueueOverwrite(QueueLadowanie, &wyniki); //Logika ładowania zawsze dostaje najnowszą serię
    }
}



