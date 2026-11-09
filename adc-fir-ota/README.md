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

## Wykrywanie braku ogniwa i analiza widma

Pusty koszyk TP4056 nie daje 0 V. Ładuje sam kondensator wyjściowy do 4,2 V, kończy, napięcie opada i ładowanie rusza od nowa. Po filtrze wygląda to jak zwykłe ogniwo (~3900 mV), więc o obecności ogniwa decydują surowe próbki sprzed filtru.

- W każdym pomiarze dla każdego kanału liczone jest odchylenie standardowe (`odch`) i wartość międzyszczytowa (`p2p`) surowych próbek. Są wypisywane w terminalu obok napięcia. Odchylenie to pierwiastek z energii widma bez składowej stałej (twierdzenie Parsevala).
- Gdy `odch` kanału napięcia przekroczy próg przez 3 pomiary z rzędu, kanał dostaje `[BRAK OGNIWA]` i 0 mV. Powrót po 3 pomiarach poniżej progu. Domyślnie próg = 0, czyli wykrywanie jest wyłączone, dopóki nie zostanie dobrany z pomiarów.

### Komendy w `pio device monitor`

| Komenda | Działanie |
|---|---|
| `zrzut <kanal> [n] [fs]` | surowe próbki z jednego kanału, np. `zrzut 0 4096 2000`; `fs=0` = najszybciej |
| `prog <mV>` | próg odchylenia dla braku ogniwa, `prog 0` wyłącza |
| `przekaznik on/off` | ręczne załączenie / rozwarcie przekaźnika |
| `logi on/off` | wyciszenie wypisywania pomiarów i IMU |
| `pomoc` | lista komend |

### Pomiar widma krok po kroku

1. Wgraj firmware (`pio run -t upload`).
2. Zainstaluj na komputerze: `pip install pyserial numpy matplotlib`.
3. Zamknij `pio device monitor`, bo skrypt potrzebuje portu. Port sprawdzisz przez `pio device list`.
4. Dla jednego koszyka zrób zrzut w każdym stanie, zmieniając tylko `--nazwa`:

   ```bash
   python narzedzia/widmo.py zrzut --port COM5 --kanal 0 --n 4096 --fs 2000 --nazwa pusty
   ```

   Stany: `pusty`, `cc` (rozładowane ogniwo), `cv` (ogniwo blisko 4,2 V), `naladowane`, `bez_zasilania` (najpierw `przekaznik off` w monitorze). Pliki trafiają do `pomiary/`.
5. Porównaj widma:

   ```bash
   python narzedzia/widmo.py porownaj pomiary/pusty_k0.csv pomiary/cc_k0.csv pomiary/cv_k0.csv pomiary/naladowane_k0.csv
   ```

6. Jeśli przy `fs=2000` piła pustego koszyka jest wolniejsza niż okno (widać tylko kawałek), powtórz z `--fs 200 --n 2048` (~10 s). Jeśli szybsza, użyj `--fs 0`.
7. Z wypisanych `odch` dobierz próg między ogniwem (wszystkie stany) a pustym koszykiem i wpisz go w monitorze (`prog 20`). Na koniec przepisz go do `domyslny_prog_odchylenia` w `include/config.h`.

Uwaga: zwykły pomiar zbiera tylko `ile_probek - ile_probek_bledu` = 50 próbek w kilka ms. Jeśli zrzut pokaże, że oscylacja jest wolniejsza, `odch` z tak krótkiego okna nie złapie jej za każdym razem. Wtedy trzeba wydłużyć serię albo oprzeć wykrywanie na zmianie wyniku między kolejnymi pomiarami.
