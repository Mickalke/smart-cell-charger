#pragma once
#include <stdint.h>
#include <math.h>

enum class StanOgniwa : uint8_t { BRAK = 0, PRZERWA = 1, NIE_LADUJE = 2, CC = 3, CV = 4, NALADOWANE = 5 };

struct ParametryLadowania {
    float pojemnosc_mah, prad_zadany_ma, prog_pradu_ma;
    float napiecie_cv_mv, napiecie_pelne_mv, soc_poczatek_cv, tau_cv_min;
};

struct OcenaOgniwa { StanOgniwa stan; float soc; float eta_s; }; //eta_s < 0: nieznany

inline float soc_z_napiecia(float mv) {
    static const float tab[][2] = {
        {3000, 0}, {3300, 3}, {3500, 10}, {3600, 20}, {3700, 35},
        {3800, 50}, {3900, 62}, {4000, 78}, {4100, 90}, {4200, 100},
    };
    constexpr int n = sizeof(tab) / sizeof(tab[0]);
    if (mv <= tab[0][0]) return tab[0][1];
    if (mv >= tab[n - 1][0]) return tab[n - 1][1];
    for (int i = 1; i < n; i++) {
        if (mv <= tab[i][0]) {
            const float t = (mv - tab[i - 1][0]) / (tab[i][0] - tab[i - 1][0]);
            return tab[i - 1][1] + t * (tab[i][1] - tab[i - 1][1]);
        }
    }
    return 100.0f;
}

inline float prad_z_napiecia(float mv, float mA_na_wolt) { return mv / 1000.0f * mA_na_wolt; }

inline OcenaOgniwa ocen_ogniwo(float napiecie_mv, float prad_ma, bool brak_ogniwa,
                               bool przekaznik_zalaczony, const ParametryLadowania &p) {
    OcenaOgniwa o = {StanOgniwa::BRAK, 0.0f, -1.0f};
    if (brak_ogniwa) return o;

    o.soc = soc_z_napiecia(napiecie_mv);
    if (!przekaznik_zalaczony) { o.stan = StanOgniwa::PRZERWA; return o; }

    const float prad_konca = p.prad_zadany_ma * 0.1f;

    if (prad_ma < p.prog_pradu_ma) {
        if (napiecie_mv >= p.napiecie_pelne_mv) { o.stan = StanOgniwa::NALADOWANE; o.soc = 100.0f; o.eta_s = 0.0f; }
        else o.stan = StanOgniwa::NIE_LADUJE;
        return o;
    }

    const float stosunek = prad_ma / prad_konca;
    const float t_cv_s = stosunek > 1.0f ? p.tau_cv_min * 60.0f * logf(stosunek) : 0.0f;

    if (napiecie_mv < p.napiecie_cv_mv) {
        o.stan = StanOgniwa::CC;
        const float brakuje = p.soc_poczatek_cv > o.soc ? p.soc_poczatek_cv - o.soc : 0.0f;
        o.eta_s = brakuje / 100.0f * p.pojemnosc_mah / prad_ma * 3600.0f + t_cv_s;
    } else {
        o.stan = StanOgniwa::CV;
        o.eta_s = t_cv_s;
    }
    return o;
}