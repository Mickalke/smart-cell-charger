# Prototyp: odczyt ADC z filtrem FIR, OTA i logi przez telnet

Autor: Grzegorz Kapusta. Osobny projekt PlatformIO, niezależny od głównego firmware'u w [`src/`](../../src). Służy do sprawdzenia toru pomiarowego na prawdziwym sprzęcie. Rozwiązania, które się sprawdzą, trafiają potem do [`src/measurement_task.cpp`](../../src/measurement_task.cpp).

## Co robi

- Co 2 s (timer FreeRTOS) mierzy wszystkie 16 kanałów multipleksera. Na każdym kanale robi serię odczytów ADC w trybie one-shot, filtruje je dolnoprzepustowym filtrem FIR (okno Hamminga) i przelicza wynik na mV z kalibracją z eFuse.
- Rozdziela wyniki na napięcia i prądy gniazd i wypisuje je w logach.
- Obsługuje aktualizacje przez Wi-Fi (ArduinoOTA, host `Smart_charger`, stały adres 192.168.1.15).
- Logi trafiają jednocześnie na port szeregowy i do klienta telnet (`telnet <IP> 23`).
- MQTT jest przygotowane, ale na razie zakomentowane.
- IMU MPU6050 po I²C (SDA GPIO8, SCL GPIO9, adres 0x68), zadanie co 100 ms ([`src/tasks/imu.cpp`](src/tasks/imu.cpp)): kalibracja offsetu żyroskopu przy starcie (ładowarka musi wtedy stać nieruchomo), kąty roll/pitch z filtru komplementarnego, kąt przechyłu od pionu. Przechył > 30° dłużej niż 2 s = ładowarka przewrócona; powrót po 3 s stania prosto.
- Przekaźnik na GPIO4 ([`src/tasks/przekaznik.cpp`](src/tasks/przekaznik.cpp)), zadanie co 100 ms: rozwarty przy starcie, przy przewróceniu, gdy MPU6050 nie odpowiada albo po poleceniu z MQTT (`charger/przekaznik`: `0`/`off`, `1`/`on`). Stan publikowany w `charger/przekaznik/stan`, kąty w `charger/imu` (JSON co 1 s).

Progi, piny i okresy IMU/przekaźnika są w [`include/config.h`](include/config.h). Do sprawdzenia na sprzęcie: czy moduł przekaźnika jest sterowany stanem wysokim (`przekaznik_aktywny_wysokim`).

## Różnice względem głównego projektu

| | Prototyp | Główny projekt (`src/pins.h`) |
|---|---|---|
| SIG multipleksera | GPIO0 | GPIO3 |
| S0–S3 | GPIO21, 7, 6, 5 | GPIO5, 6, 7, 10 |
| Napięcie gniazd | kanały nieparzyste | kanały parzyste |
| Prąd gniazd | kanały parzyste | kanały nieparzyste |
| Filtr FIR | 5010 współczynników, cała seria | 41 współczynników (rząd 40) |

Przypisanie pinów i kanałów trzeba uzgodnić z rzeczywistym okablowaniem.

## Uruchomienie

Utwórz plik `include/secret.h` z danymi sieci Wi-Fi. Jest w `.gitignore`, więc nie trafi do repozytorium:

```cpp
#pragma once
#define WIFI_name "nazwa-sieci"
#define WIFI_pass "haslo"
```

Potem w tym folderze:

```bash
pio run -t upload
```
