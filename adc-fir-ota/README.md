# Prototyp: odczyt ADC z filtrem FIR, OTA i logi przez telnet

Autor: Grzegorz Kapusta. Osobny projekt PlatformIO, niezależny od głównego firmware'u w [`src/`](../../src). Służy do sprawdzenia toru pomiarowego na prawdziwym sprzęcie. Rozwiązania, które się sprawdzą, trafiają potem do [`src/measurement_task.cpp`](../../src/measurement_task.cpp).

## Co robi

- Co 1 s (timer FreeRTOS; pełna seria trwa ok. 1,2 s, więc serie idą jedna po drugiej) mierzy wszystkie 16 kanałów multipleksera. Na każdym kanale robi serię odczytów ADC w trybie one-shot, filtruje je dolnoprzepustowym filtrem FIR (okno Hamminga) i przelicza wynik na mV z kalibracją z eFuse.
- Rozdziela wyniki na napięcia i prądy gniazd i wypisuje je w logach.
- Obsługuje aktualizacje przez Wi-Fi (ArduinoOTA, host `Smart_charger`, stały adres 192.168.1.15).
- Logi trafiają jednocześnie na port szeregowy i do klienta telnet (`telnet <IP> 23`).
- MQTT jest przygotowane, ale na razie zakomentowane.
- IMU MPU6050 po I²C (SDA GPIO8, SCL GPIO9, adres 0x68), zadanie co 100 ms ([`src/tasks/imu.cpp`](src/tasks/imu.cpp)): kalibracja offsetu żyroskopu przy starcie (ładowarka musi wtedy stać nieruchomo), kąty roll/pitch z filtru komplementarnego, kąt przechyłu od pionu. Przechył > 30° dłużej niż 2 s = ładowarka przewrócona; powrót po 3 s stania prosto.
- Przekaźnik na GPIO10 ([`src/tasks/przekaznik.cpp`](src/tasks/przekaznik.cpp)), zadanie co 100 ms: rozwarty przy starcie, przy przewróceniu, gdy MPU6050 nie odpowiada, po poleceniu z MQTT (`charger/przekaznik`: `0`/`off`, `1`/`on`), przy alarmie logiki ładowania i na czas próby obecności ogniw. Stan publikowany w `charger/przekaznik/stan`, kąty w `charger/imu` (JSON co 1 s).
- Logika ładowania ([`src/tasks/ladowanie.cpp`](src/tasks/ladowanie.cpp)): stan każdego gniazda, czasy, mAh, SoC, pojemność, liczba ładowań i zabezpieczenia. Opis niżej.

Progi, piny i okresy IMU/przekaźnika są w [`include/config.h`](include/config.h). Do sprawdzenia na sprzęcie: czy moduł przekaźnika jest sterowany stanem wysokim (`przekaznik_aktywny_wysokim`).

## Okablowanie

Jedno źródło prawdy to [`include/config.h`](include/config.h). Te same wartości ma `kladudiusz_w_szokuu/src/pins.h`.

| | |
|---|---|
| SIG multipleksera | GPIO0 |
| S0–S3 | GPIO21, 7, 6, 5 |
| Napięcie gniazd 1–8 | kanały C0–C7 (dzielnik 1:2) |
| Prąd gniazd 1–8 (PROG) | kanały C8–C15 |
| Przekaźnik | GPIO10 |
| MPU6050 | SDA GPIO8, SCL GPIO9 |

## Logika ładowania

Biblioteka `ChargeLogic` leży w [`../kladudiusz_w_szokuu/lib/ChargeLogic`](../kladudiusz_w_szokuu/lib/ChargeLogic) (tam jest jej opis i testy: `pio test -e native` w folderze `kladudiusz_w_szokuu`). Ten projekt dołącza ją przez `lib_extra_dirs` w `platformio.ini`, więc kod jest w repozytorium tylko raz.

Przepływ danych:

1. Task odczytu zapisuje w paczce próbek czas początku i końca serii (`start_ms`, `koniec_ms`).
2. Task filtru po każdej serii wpisuje wyniki do skrzynki `QueueLadowanie` (kolejka o długości 1, nadpisywana).
3. Task `Ladowanie` zamienia wyniki (mV w Q8) na wolty i ampery (`I = V_PROG / R_PROG × 1200`) i podaje je do `ChargeLogic`. Serię, która zaczęła się przed przełączeniem przekaźnika albo zanim napięcia się ustaliły (`czas_ustalenia_po_rozwarciu`, `czas_ustalenia_po_zalaczeniu`), pomija.
4. Wynik wraca do przekaźnika dwiema flagami: `ladowanie_odetnij` (błąd w gnieździe: 4,25 V, przetężenie, limit czasu) i `ladowanie_proba` (prośba o rozwarcie przekaźnika na `czas_proby_obecnosci`, żeby odróżnić puste gniazdo od naładowanego ogniwa; przy zasilaniu oba dają ~4,2 V i 0 A).

Dla MQTT i WWW ([`include/ladowanie.h`](include/ladowanie.h)):

```cpp
charge::ChargerSummary s = ladowanie_podsumowanie(); //Stan 8 gniazd, bezpieczne z każdego taska
ladowanie_kasuj_blad(gniazdo);                       //0-7, skasowanie błędu
```

Liczniki gniazd (zakończone ładowania, ładunek, cykle) są zapisywane w NVS po każdym zakończonym ładowaniu i co 10 min.

Do sprawdzenia na sprzęcie: jak szybko po rozwarciu przekaźnika napięcie pustego gniazda spada poniżej 2 V (kondensator na wyjściu TP4056 rozładowuje się przez dzielnik 2 × 100 kΩ). Od tego zależą `czas_ustalenia_po_rozwarciu` i `czas_proby_obecnosci` w `config.h`.

## Uruchomienie

Dane sieci Wi-Fi i brokera MQTT są w `include/secrets.h` (wzór: `include/secrets_example.txt`).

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
| `przekaznik on/off` | ręczne załączenie / rozwarcie przekaźnika, zapamiętane w NVS (przeżywa restart) |
| `logi on/off` | wyciszenie wypisywania pomiarów i IMU |
| `stan` | stan gniazd z logiki ładowania |
| `kasuj <gniazdo>` | skasowanie błędu w gnieździe 1–8 |
| `kanal <0-15>` | trzyma multiplekser na jednym kanale i co 0,5 s wypisuje odczyt ADC (pomiar multimetrem), Enter kończy |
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
