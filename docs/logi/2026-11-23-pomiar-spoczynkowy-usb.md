# Pomiar spoczynkowy po USB (przekaźnik rozwarty)

- **Data:** 2026-11-23
- **Warunki:** zasilanie wyłącznie z portu USB laptopa (bez zewnętrznego zasilacza 5 V), przekaźnik ręcznie wyłączony (`przekaznik off`, zapisane w NVS), włożone 3 ogniwa 18650 (gniazda 1, 4, 8), pozostałe gniazda puste.
- **Cel:** weryfikacja poprawności odczytów ADC, mapowania multipleksera `CD74HC4067`, czujnika IMU `MPU6050` oraz bazowego poziomu szumu (`odch`, `p2p`) bez zasilania modułów TP4056.

## Zrzut z Serial Monitora

```text
IMU: a=[0.07 0.03 1.00] g  g=[0.0 0.0 0.1] st/s  roll=1.5 pitch=-3.7 przechyl=4.0 st  T=27.3 C
Kanal  0 [C8 ] (ogniwo):  4026.000 mV  odch=   2.21  p2p=   10.0 mV
Kanal  1 [C9 ] (ogniwo):     6.000 mV  odch=   1.69  p2p=   12.0 mV
Kanal  2 [C10] (ogniwo):     6.000 mV  odch=   1.67  p2p=   10.0 mV
Kanal  3 [C11] (ogniwo):  4000.000 mV  odch=   2.51  p2p=   22.0 mV
Kanal  4 [C12] (ogniwo):     6.000 mV  odch=   1.81  p2p=   10.0 mV
Kanal  5 [C13] (ogniwo):     6.000 mV  odch=   1.80  p2p=   10.0 mV
Kanal  6 [C14] (ogniwo):     6.000 mV  odch=   1.44  p2p=   10.0 mV
Kanal  7 [C15] (ogniwo):  3848.000 mV  odch=   2.33  p2p=   16.0 mV
Kanal  8 [C0 ] (prad  ):     3.000 mV  odch=   0.61  p2p=    4.0 mV
Kanal  9 [C1 ] (prad  ):     3.000 mV  odch=   0.89  p2p=    4.0 mV
Kanal 10 [C2 ] (prad  ):     3.000 mV  odch=   0.71  p2p=    5.0 mV
Kanal 11 [C3 ] (prad  ):     3.000 mV  odch=   0.56  p2p=    3.0 mV
Kanal 12 [C4 ] (prad  ):     3.000 mV  odch=   0.78  p2p=    5.0 mV
Kanal 13 [C5 ] (prad  ):     3.000 mV  odch=   0.71  p2p=    4.0 mV
Kanal 14 [C6 ] (prad  ):     3.000 mV  odch=   0.82  p2p=    5.0 mV
Kanal 15 [C7 ] (prad  ):     3.000 mV  odch=   0.58  p2p=    3.0 mV

Czas od startu: 79 s, powod restartu: USB
Ogniwa: 3, laduje: 0, alarm: nie, przekaznik: rozwarty (recznie wylaczony: "przekaznik on" wlacza)
  1  idle      none              4.026 V  0.003 A  SoC  86.6%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  2  empty     none              0.006 V  0.003 A  SoC  -1.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  3  empty     none              0.006 V  0.003 A  SoC  -1.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  4  idle      none              4.000 V  0.003 A  SoC  84.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  5  empty     none              0.006 V  0.003 A  SoC  -1.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  6  empty     none              0.006 V  0.003 A  SoC  -1.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  7  empty     none              0.006 V  0.003 A  SoC  -1.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
  8  idle      none              3.848 V  0.003 A  SoC  66.0%       0 mAh  poj     0 mAh      0s  do pelna     -1s  ladowan 0
```

## Wnioski

- **Ogniwa (gniazda 1, 4, 8):** stabilne odczyty OCV (`4,026 V`, `4,000 V`, `3,848 V`), odchylenie standardowe w spoczynku `odch = 2,21–2,51 mV`.
- **Puste gniazda (2, 3, 5, 6, 7):** `0,006 V`, poprawnie wykryte jako `empty`.
- **Kanały prądowe (`C0–C7`):** `3,0 mV` (`0,003 A`), szum `odch = 0,56–0,89 mV`.
- **Uwaga dot. zasilania USB:** próba załączenia przekaźnika na samym zasilaniu USB z laptopa (bez zewnętrznego zasilacza 5 V) powoduje natychmiastowy restart ESP32 (spadek zasilania / brownout). Do testów ładowania CC/CV i dobrania `prog_odchylenia` wymagany jest zewnętrzny zasilacz 5 V.
