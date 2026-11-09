#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"
#include "odczyt_adc.h"
#include "filtry.h"


TaskHandle_t filtr = NULL;



//Współczynniki w Q15, wartości -331..3272 -> int16_t wystarcza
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


constexpr int DZIELNIK_FRAC = 8;
static int32_t oblicz_dzielnik(uint32_t r_gora, uint32_t r_dol){
    return (int32_t)((((uint64_t)(r_gora + r_dol) << DZIELNIK_FRAC) + r_dol / 2) / r_dol);
}


void filtr_fir(void *pvParameters){

    (void)pvParameters;
    static PaczkaProbek paczka;
    static WynikiFiltru wyniki;

    static int32_t dzielnik[ile_ogniw];
    for (int i = 0; i < ile_ogniw; i++){
        dzielnik[i] = oblicz_dzielnik(dzielniki[i].r_gora, dzielniki[i].r_dol);
    }

    for(;;){
        //Czekamy aż task odczytu wyśle paczkę z próbkami wszystkich kanałów
        if (xQueueReceive(QueueRawData, paczka, portMAX_DELAY) != pdTRUE) continue;

        //Kanały 0..7: napięcie ogniwa - odwrócenie dzielnika napięcia
        for (int kanal = 0; kanal < kanal_pradu_0; kanal++){
            int32_t fir = oblicz_fir(paczka[kanal]);
            wyniki[kanal] = (fir * dzielnik[kanal] + (1 << (DZIELNIK_FRAC - 1))) >> DZIELNIK_FRAC;
        }
        //Kanały 8..15: napięcie = prąd ładowania - bez przeliczania
        for (int kanal = kanal_pradu_0; kanal < ile_kanalow; kanal++){
            wyniki[kanal] = oblicz_fir(paczka[kanal]);
        }

        xQueueSend(QueueFilteredData, wyniki, 0);
    }
}



