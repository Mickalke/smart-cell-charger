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
    int64_t suma_wyjsc = 0;
    int ile_wyjsc = 0;

    for (int n = ile_probek_bledu + FIR_N - 1; n < ile_probek; n++){

        //mV (Q0) * współczynnik (Q15) -> Q15; int64, bo dla pełnego zakresu uint16_t suma przekracza int32
        int64_t y = 0;
        for (int k = 0; k < FIR_N; k++){
            y = y + (int32_t)fir_wsp[k] * probki[n - k];
        }
        suma_wyjsc = suma_wyjsc + y;
        ile_wyjsc++;
    }

    //Q15 -> Q8 (dzielenie przez 2^(15-8)) i średnia z wyjść, z zaokrągleniem
    int64_t dzielnik = (int64_t)ile_wyjsc << (FIR_FRAC - Q_FRAC);
    return (int32_t)((suma_wyjsc + dzielnik / 2) / dzielnik);
}


//Współczynniki dzielników napięcia kanałów 0..7: (r_gora + r_dol) / r_dol w Q16 (pomnożone przez 65536)
constexpr int WSP_FRAC = 16;
static int32_t wsp_dzielnika_q[ile_ogniw];

//Liczy tablicę współczynników z rezystorów podanych w config.h (raz, przy starcie filtru)
static void dzielniki_init(){
    for (int i = 0; i < ile_ogniw; i++){
        int64_t licznik = (int64_t)(dzielniki[i].r_gora + dzielniki[i].r_dol) << WSP_FRAC;
        int64_t mianownik = dzielniki[i].r_dol;
        wsp_dzielnika_q[i] = (int32_t)((licznik + mianownik / 2) / mianownik);
        Serial.printf("Kanal %d: dzielnik x%.5f\n", i, wsp_dzielnika_q[i] / 65536.0f);
    }
}

//Napięcie na wejściu ADC [mV Q8] -> napięcie ogniwa przed dzielnikiem [mV Q8], dla kanałów 0..7
//int64, bo mV w Q8 (~2^20) razy współczynnik Q16 (~2^18) nie mieści się w int32
static int32_t przelicz_dzielnik(int32_t mv_q, int kanal){
    if (kanal < 0 || kanal >= ile_ogniw) return mv_q;

    int64_t iloczyn = (int64_t)mv_q * wsp_dzielnika_q[kanal];
    return (int32_t)((iloczyn + (1 << (WSP_FRAC - 1))) >> WSP_FRAC); //Powrót z Q8*Q16 do Q8 z zaokrągleniem
}


void filtr_fir(void *pvParameters){

    (void)pvParameters;
    static PaczkaProbek paczka;
    static WynikiFiltru wyniki;

    dzielniki_init();

    for(;;){
        //Czekamy aż task odczytu wyśle paczkę z próbkami wszystkich kanałów
        if (xQueueReceive(QueueRawData, &paczka, portMAX_DELAY) != pdTRUE) continue;

        for (int kanal = 0; kanal < ile_kanalow; kanal++){
            wyniki[kanal][WYNIK_KANAL] = kanal;
            int32_t wartosc = oblicz_fir(paczka.probki[kanal]);

            //Kanały 0..7: napięcie ogniwa - odwrócenie dzielnika napięcia
            //Kanały 8..15: napięcie = prąd ładowania - bez przeliczania
            if (kanal < kanal_pradu_0) wartosc = przelicz_dzielnik(wartosc, kanal);

            wyniki[kanal][WYNIK_WARTOSC] = wartosc;
        }

        xQueueSend(QueueFilteredData, wyniki, 0);
    }
}



