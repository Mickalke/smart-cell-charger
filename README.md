<p align="center">
  <img src="docs/img/banner.svg" alt="Inteligentna ładowarka do ogniw 18650" width="100%">
</p>

<p align="center">
  <img alt="ESP32-C3" src="https://img.shields.io/badge/MCU-ESP32--C3-E7352C">
  <img alt="FreeRTOS" src="https://img.shields.io/badge/RTOS-FreeRTOS-2E7D32">
  <img alt="PlatformIO" src="https://img.shields.io/badge/build-PlatformIO-F5822A">
  <img alt="8 gniazd 18650" src="https://img.shields.io/badge/gniazda-8%20%C3%97%2018650-0969DA">
</p>

Ładowarka 8 ogniw Li-ion 18650 zbudowana z gotowych modułów TP4056 i sterowana przez ESP32-C3. W każdym gnieździe mierzy napięcie ogniwa i prąd ładowania, rozpoznaje fazę ładowania i pokazuje dane na żywo na stronie WWW hostowanej na mikrokontrolerze.

Projekt zespołowy z przedmiotu ZZUM, AGH.

> [!WARNING]
> Ogniwa Li-ion przy złym ładowaniu mogą się zapalić. Nie zostawiaj ładowarki bez nadzoru, nie ładuj ogniw uszkodzonych ani spuchniętych i nie omijaj zabezpieczeń sprzętowych (DW01, bezpiecznik).

## Spis treści

- [Funkcje](#funkcje)
- [Schemat blokowy](#schemat-blokowy)
- [Tok przetwarzania danych](#tok-przetwarzania-danych)
- [Sprzęt](#sprzęt)
- [Oprogramowanie](#oprogramowanie)
- [Struktura repozytorium](#struktura-repozytorium)
- [Kompilacja i testy](#kompilacja-i-testy)
- [Zespół](#zespół)
- [Stan prac](#stan-prac)

## Funkcje

- **Pomiar:** napięcie ogniwa i prąd ładowania w każdym z 8 gniazd.
- **Filtracja:** cyfrowy filtr FIR rzędu 40, osobno dla każdego kanału, usuwa szum ADC.
- **Wykrywanie ogniw:** obecność ogniwa w gnieździe i liczba włożonych ogniw.
- **Fazy ładowania:** wstępne, CC (stały prąd), CV (stałe napięcie), naładowane, błąd.
- **Parametry:** czas ładowania, czas do naładowania, wprowadzony ładunek (mAh), stan naładowania (%), szacowana pojemność, liczba ładowań.
- **Odcinanie zasilania:** przekaźnik wyłącza wszystkie ładowarki naraz, automatycznie albo z poziomu strony WWW.
- **Czujnik położenia:** przechylenie o więcej niż 30° przez 2 s wyłącza ładowanie (MPU6050).
- **Zabezpieczenia programowe:** limit czasu ładowania, próg napięcia 4,25 V, alarm.
- **Strona WWW:** działa na ESP32-C3 i pokazuje dane na żywo; dane trafiają też na serwer przez MQTT.

## Schemat blokowy

<p align="center">
  <img src="docs/img/schemat-blokowy.svg" alt="Schemat blokowy połączeń ładowarki" width="100%">
</p>

Zasilanie idzie dwiema drogami:
- **5 V za przekaźnikiem** zasila tylko moduły TP4056, więc rozwarcie przekaźnika wyłącza wszystkie ładowarki.
- **5 V stałe** zasila ESP32-C3, multiplekser i cewkę przekaźnika. Dzięki temu pomiary i strona WWW działają dalej po odcięciu ładowania.

## Tok przetwarzania danych

<p align="center">
  <img src="docs/img/tok-przetwarzania.svg" alt="Tok przetwarzania danych od pomiaru do WWW i przekaźnika" width="100%">
</p>

Tor sygnału: TP4056 → dzielniki (tylko napięcie) → multiplekser 16:1 → ADC ESP32-C3 → filtr FIR → logika ładowania → Wi-Fi (WWW, MQTT).

## Sprzęt

| Element | Szt. | Rola |
|---|:---:|---|
| ESP32-C3 (DevKit / SuperMini) | 1 | sterowanie, ADC, Wi-Fi |
| Moduł TP4056 z zabezpieczeniem DW01 | 8 | ładowanie CC/CV do 4,2 V, 1 A |
| Obudowa z gniazdami na ogniwa (druk 3D) | 1 | dedykowane gniazda ogniw zamiast koszyków |
| CD74HC4067M (moduł) | 1 | multiplekser analogowy 16:1 |
| Rezystor 100 kΩ | 16 | dzielniki napięcia 1:2 |
| Rezystor 10 kΩ | 16 | separacja pinów PROG (8), podciąganie konwerterów (8) |
| Tranzystor N-MOSFET | 4 | konwersja poziomów S0–S3, 3,3 V → 5 V |
| Moduł przekaźnika 5 V, styki > 10 A | 1 | odcięcie zasilania modułów |
| Moduł IMU MPU6050 (GY-521) | 1 | wykrywanie przechylenia |
| Zasilacz 5 V, min. 10 A | 1 | zasilanie ładowarek i elektroniki |
| Bezpiecznik ok. 10 A z oprawką | 1 | zabezpieczenie wejścia zasilania |
| Płytka uniwersalna, przewody, złącza | – | montaż |

### Pomiar

- **Napięcie:** BAT+ → dzielnik 1:2 (100 kΩ / 100 kΩ). Napięcie 4,2 V daje 2,1 V na wejściu multipleksera.
- **Prąd:** napięcie pinu PROG przez rezystor 10 kΩ, bez dzielnika. Wzór z noty TP4056: `I = V_PROG / R_PROG × 1200`, czyli przy R_PROG = 1,2 kΩ napięcie 1 V odpowiada 1 A.
- **Multiplekser:** 16 kanałów C0–C15 (napięcie i prąd gniazd 1–8) trafia na jedno wejście ADC1. ESP32-C3 przełącza kolejny kanał co 200 ms i w trakcie pomiaru czyta ADC bezpośrednio (direct read), więc pełny cykl 16 kanałów trwa 3,2 s. Adres S0–S3 idzie przez konwertery poziomów na tranzystorach N-MOSFET.

### Sterowanie

- Przekaźnik jest domyślnie rozwarty i odcina 5 V wszystkim modułom TP4056.
- Czujnik MPU6050: przechylenie o więcej niż 30° przez 2 s → wyłączenie ładowania.

## Oprogramowanie

Środowisko: VS Code + PlatformIO, framework Arduino / ESP-IDF, FreeRTOS.

| Zadanie FreeRTOS | Okres | Co robi |
|---|---|---|
| Pomiar | kanał co 200 ms, kopia co 1 s | tylko odczyt: przełącza kanał multipleksera co 200 ms, zbiera serię 256 surowych odczytów ADC1 one-shot (direct read) i co 1 s wysyła kopię bufora wszystkich kanałów do kolejki każdego zadania, które jej potrzebuje |
| Logika ładowania | 1 s | stan gniazd, wykrywanie ogniw, czas, mAh, SoC, pojemność, zabezpieczenia |
| Przekaźnik | 100 ms | logika odłączania zasilania: alarm, przewrócenie, polecenie z WWW, próba obecności ogniw |
| IMU | 100 ms | kąt przechyłu z MPU6050, wykrywanie przewrócenia |
| Komunikacja | 100 ms | strona WWW, MQTT, polecenia od użytkownika |

**Surowe próbki zamiast gotowych wyników (gałąź `surowe-probki`).** Zadanie pomiarowe niczego nie liczy: każde zadanie dostaje przez własną kolejkę kopię surowych próbek (`src/raw_frame.h`, ok. 8 KB) i samo liczy, czego potrzebuje. Wspólne obliczenia są w `src/adc_dsp.*`: filtr FIR rzędu 40 (okno Hamminga) i przeliczenie na mV z kalibracją eFuse. Logika ładowania zamienia je na napięcie i prąd gniazd, a komunikacja ma kopię do MQTT. Tryb symulacji działa jak wcześniej, z gotowymi ramkami.

Zadania wymieniają dane przez kolejkę (ramka pomiarowa) i mutex (wyniki logiki ładowania). Ramka zawiera ostatnie wartości wszystkich kanałów; gniazdo, którego kanały zmierzono przed przełączeniem przekaźnika, jest oznaczone jako nieważne do następnego pomiaru.

### Stany gniazda

```mermaid
stateDiagram-v2
    direction LR
    state "Nieznany" as Unknown
    state "Pusty" as Empty
    state "Wstępne" as Pre
    state "Naładowane" as Full
    state "Błąd" as Error
    [*] --> Unknown
    Unknown --> Empty: brak ogniwa
    Unknown --> CC: płynie prąd
    Empty --> Pre: ogniwo rozładowane
    Empty --> CC: włożono ogniwo
    Pre --> CC: V ≥ 2,9 V
    CC --> CV: V ≥ 4,15 V
    CV --> Full: prąd spadł do I_set/10
    CC --> Error: 4,25 V, przetężenie, limit czasu
    CV --> Error
    Full --> CC: nowe ogniwo
    Error --> Empty: wyjęcie ogniwa
```

Szczegóły (wszystkie stany, sposób liczenia SoC, czasu i pojemności, ograniczenia) są w [lib/ChargeLogic/README.md](lib/ChargeLogic/README.md).

## Struktura repozytorium

```text
.
├── .github/CODEOWNERS     kto przegląda zmiany w której części kodu
├── docs/
│   ├── img/               grafiki do README
│   └── raporty/           raporty z zajęć (PDF)
├── lib/
│   ├── ChargeLogic/       logika ładowania, niezależna od sprzętu
│   │   ├── README.md      opis modułu i interfejsu dla reszty zespołu
│   │   └── src/           stany gniazd, SoC, czas, pojemność, liczniki
│   └── CellSim/           model ogniwa z TP4056 i scenariusz do testów i symulacji
├── src/                   kod ESP32-C3
│   ├── main.cpp           start zadań FreeRTOS
│   ├── pins.h             piny i kanały multipleksera (do ustalenia)
│   ├── measurement_task.* pomiar: multiplekser, ADC, filtr FIR
│   ├── charge_task.*      logika ładowania
│   ├── relay.*            przekaźnik i logika odłączania zasilania
│   ├── imu_task.*         MPU6050, wykrywanie przewrócenia
│   ├── comm_task.*        WWW i MQTT (na razie port szeregowy)
│   └── simulated_cells.*  tryb symulacji zamiast pomiarów
├── test/
│   └── test_charge_logic/ testy logiki i scenariusza symulacji
├── prototypes/
│   └── adc-fir-ota/       prototyp toru pomiarowego: ADC z FIR, OTA, logi przez telnet (osobny projekt PlatformIO)
├── CONTRIBUTING.md        gałęzie, pull requesty, commity
└── platformio.ini
```

Szkielety zadań zawierają oznaczenia `TODO` w miejscach do uzupełnienia. Każde zadanie jest w osobnym pliku, więc praca w kilka osób rzadko daje konflikty w gicie. Zasady pracy z gałęziami i pull requestami są w [CONTRIBUTING.md](CONTRIBUTING.md).

## Kompilacja i testy

Wymagany [PlatformIO](https://platformio.org/) (rozszerzenie `platformio.platformio-ide` do VS Code albo `pip install platformio`). Projekt używa platformy [pioarduino](https://github.com/pioarduino/platform-espressif32) (Arduino 3.x), która działa natywnie także na Macach z Apple Silicon, ale wymaga, żeby PlatformIO działało na Pythonie 3.10 lub nowszym.

Debugowanie: płytka podłączona przez złącze USB samego ESP32-C3, w IDE „PlatformIO: Start Debugging” (wbudowany debugger `esp-builtin`, zatrzymanie na początku `setup()`).

Testy logiki na komputerze, bez płytki:

```bash
pio test -e native
```

Kompilacja, wgranie na ESP32-C3 i podgląd portu szeregowego:

```bash
pio run -e esp32c3
```

```bash
pio run -e esp32c3 -t upload
```

```bash
pio device monitor
```

### Tryb symulacji

Środowisko `esp32c3-sim` zamiast pomiarów uruchamia model 8 ogniw, a czas płynie w nim 10 razy szybciej. Wystarczy sama płytka ESP32-C3, bez ładowarek i multipleksera. Przydaje się do pracy nad stroną WWW, MQTT i logiką przekaźnika, zanim gotowy będzie sprzęt.

```bash
pio run -e esp32c3-sim -t upload
```

Scenariusz (w czasie symulacji):
- na starcie gniazda są w różnych stanach: ładowanie wstępne, CC, kończące się CV, pełne, puste;
- po 20 min ogniwo z gniazda 3 zostaje wyjęte;
- po 30 min do gniazda 5 trafia nowe ogniwo.

Co 5 s stan gniazd jest wypisywany na port szeregowy. Polecenia wpisywane w `pio device monitor`:

| Polecenie | Działanie |
|---|---|
| `off` | wyłączenie ładowania (rozwarcie przekaźnika) |
| `on` | ponowne włączenie ładowania |
| `reset N` | skasowanie błędu w gnieździe N (1–8) |

## Zespół

Michał Floras, Grzegorz Kapusta, Mateusz Szwaja. Każda osoba odpowiada za jeden fragment sprzętu, jedno zadanie FreeRTOS i jeden kanał komunikacji lub prezentacji.

| Obszar | Michał Floras | Grzegorz Kapusta | Mateusz Szwaja |
|---|---|---|---|
| Sprzęt | logika multipleksera: licznik binarny S0–S3, przełączanie kanałów C0–C15 | tor pomiarowy: dzielniki 1:2, pomiar prądu z PROG, kalibracja ADC | IMU MPU6050: kalibracja i filtrowanie odczytów |
| Zadanie FreeRTOS | logika ładowania (co 1 s) | pomiar + filtr FIR | IMU (co 100 ms) |
| Przetwarzanie danych | faza ładowania, czas ładowania i do naładowania, stan % ogniwa, pojemność mAh, cykle ładowania, wykrywanie ogniw | implementacja filtru FIR 40. rzędu dla 8 ogniw | zebranie danych i dobór współczynników FIR, odrzucanie wadliwych próbek |
| Bezpieczeństwo | zabezpieczenia programowe: limit czasu, próg 4,25 V, alarm | sterowanie przekaźnikiem (MQTT) | logika odłączania zasilania po przechyleniu |
| Komunikacja / prezentacja | grafika na GitHub, README | MQTT: wysyłanie danych na serwer | strona WWW: kod HTML, wyświetlanie danych |
| Wykonanie | montaż płytki (wspólnie) | obudowa | montaż płytki (wspólnie) |

Wspólnie: testy integracyjne całego toru i harmonogram prac (do ustalenia).

## Stan prac

- [x] Założenia projektu i dobór elementów
- [x] Schematy blokowe: połączenia i tok przetwarzania
- [x] Logika etapu ładowania z testami (`lib/ChargeLogic`)
- [x] `main.cpp` i szkielety wszystkich zadań FreeRTOS
- [x] Tryb symulacji bez sprzętu (`esp32c3-sim`)
- [ ] Ustalenie pinów i przypisania kanałów C0–C15 (`src/pins.h`)
- [x] Odczyt ADC i filtr FIR z prototypu przeniesione do `src/measurement_task.cpp`
- [ ] Długość filtru FIR (raport: rząd 40, prototyp: 5010 współczynników) i odrzucanie wadliwych próbek
- [ ] Logika odłączania zasilania (wersja wstępna działa)
- [ ] IMU: odczyt MPU6050, kalibracja i filtrowanie
- [ ] Strona WWW
- [ ] MQTT
- [ ] Pierwsza kompilacja i uruchomienie na ESP32-C3
- [ ] Obudowa z gniazdami na ogniwa (druk 3D)
- [ ] Montaż i kalibracja na prawdziwym sprzęcie
