# ChargeLogic — przetwarzanie danych na etapie ładowania

Moduł dla każdego z 8 gniazd ustala:
- stan ładowania (Precharge, CC, CV, Full, Error),
- czy w gnieździe jest ogniwo,
- czas ładowania i czas do naładowania,
- wprowadzony ładunek (mAh) i stan naładowania (%),
- szacowaną pojemność ogniwa,
- liczniki ładowań.

Logika nie zależy od sprzętu, więc testuje się ją na komputerze.

## Struktura

| Plik | Rola |
|---|---|
| `src/charge_types.h` | typy wejścia i wyjścia: umowa z resztą zespołu |
| `src/charge_config.h` | progi TP4056, limity bezpieczeństwa, stałe estymacji |
| `src/soc_estimator.*` | SoC z napięcia, SoC w CV, stała czasowa CV, pojemność |
| `src/slot_tracker.*` | maszyna stanów jednego gniazda, sesja ładowania, liczniki |
| `src/charge_manager.*` | 8 gniazd, liczba ogniw, alarm, prośby do logiki przekaźnika |
| `../../src/charge_task.*` | zadanie FreeRTOS (co 1 s), mutex na wynik, liczniki w NVS |
| `../CellSim/` | model ogniwa z TP4056 i scenariusz trybu symulacji |
| `../../test/test_charge_logic/` | testy Unity z modelem ogniwa i TP4056 |

## Przepływ danych

```mermaid
flowchart LR
    M["Zadanie pomiarowe<br/>ADC + multiplekser + FIR"] -- "MeasurementFrame co 1 s<br/>xQueueOverwrite" --> C["charge_task<br/>ChargeManager"]
    C -- "ChargerSummary<br/>charge_get_summary()" --> W["WWW / MQTT"]
    C -- "request_power_cut<br/>request_presence_probe" --> R["Logika przekaźnika"]
    W -- "charge_request_error_reset()" --> C
```

## Umowa z zadaniem pomiarowym

Co ok. 1 s zadanie pomiarowe wpisuje jedną `MeasurementFrame` (8 gniazd) przez `xQueueOverwrite` do kolejki o długości 1. Pola ramki:

- `voltage_v`: napięcie ogniwa po przeliczeniu dzielnika (× 2).
- `current_a`: prąd liczony z napięcia na pinie PROG: `I = V_PROG / R_PROG × 1200` (funkcja `prog_voltage_to_current()`).
- `valid = false`: próbka odrzucona albo filtr FIR jeszcze się ustala po przełączeniu przekaźnika.
- `chargers_powered`: stan przekaźnika.

## Stany gniazda

```mermaid
stateDiagram-v2
    [*] --> Unknown
    Unknown --> Empty: próba, V < 2 V
    Unknown --> Idle: próba, V > 2 V
    Unknown --> CC: płynie prąd
    Empty --> CC: płynie prąd
    Idle --> CC: płynie prąd
    Idle --> Full: 10 s bez prądu
    Empty --> Precharge: prąd przy V < 2,9 V
    Precharge --> CC: V ≥ 2,95 V
    CC --> CV: V ≥ 4,15 V
    CV --> Full: prąd spadł do I_set/10 i zanikł
    CC --> Unknown: nagły zanik prądu
    CV --> Unknown: nagły zanik prądu
    Full --> CC: prąd przy OCV < 4,0 V, nowe ogniwo
    CC --> Error: przepięcie, przetężenie, limit czasu
    CV --> Error: przepięcie, przetężenie, limit czasu
    Precharge --> Error: limit 30 min
    Error --> Empty: próba, brak ogniwa
    Error --> Unknown: reset z WWW
```

## Jak liczone są wartości

- **Czas ładowania**: suma czasu w stanach Precharge, CC i CV.
- **Ładunek**: całka z prądu, `mAh = I · dt / 3,6`.
- **SoC**:
  - w CC z napięcia spoczynkowego `V − I·R`, odczytanego z tablicy OCV;
  - w CV liniowo z prądem, od początku jego spadku do `I_term` (przy wykładniczym zaniku prądu pozostały ładunek jest proporcjonalny do `I − I_term`);
  - w trakcie sesji SoC nie maleje.
- **Czas do naładowania**:
  - w CC: brakujący ładunek do CV podzielony przez prąd, plus `τ·ln(I/I_term)`;
  - w CV: `τ·ln(I/I_term)`, gdzie `τ` jest mierzone z zaniku prądu.
- **Pojemność**: `ładunek / (1 − SoC_start)`. Wynik jest wiarygodny, gdy ładowanie zaczęło się poniżej 20 %.
- **Cykle**: zakończone ładowania oraz cykle równoważne (suma mAh / pojemność). Są liczone dla gniazda, nie dla ogniwa, bo ogniwa nie mają identyfikatora.

Wyniki w symulacji (ogniwo 3000 mAh, start od 5 %):
- SoC różni się od prawdziwego o mniej niż 4 punkty procentowe.
- Szacowana pojemność wynosi 2990 mAh.
- Czas do naładowania myli się o ok. 15 % na początku i o kilka sekund w fazie CV.

## Ograniczenia, do uzgodnienia w zespole

- **Puste gniazdo i naładowane ogniwo wyglądają tak samo** przy włączonym zasilaniu: ~4,2 V i 0 A. Rozróżnia je dopiero krótkie (5 s, tyle trwa ponowny pomiar wszystkich 16 kanałów multipleksera) rozwarcie przekaźnika, o które moduł prosi flagą `request_presence_probe`. Bez tego gniazdo zostaje w stanie Unknown albo Full.
- **Próba wyłącza na chwilę wszystkie ładowarki.** Moduł prosi o nią:
  - od razu, gdy któreś gniazdo jest Unknown;
  - co `probe_interval_s` (5 min), gdy któreś gniazdo nie ładuje.

  To ok. 290 przełączeń przekaźnika na dobę.
- **Tablica OCV i `internal_resistance_ohm` to wartości typowe.** Najlepiej zmierzyć je na Waszych ogniwach i gniazdach obudowy.
- **Próg 4,25 V jest blisko napięcia CV TP4056** (4,2 V ± 1 %). Fałszywe alarmy zależą od kalibracji ADC.

## Testy

```bash
pio test -e native
```

## Podłączenie w `main.cpp`

```cpp
QueueHandle_t mailbox = xQueueCreate(1, sizeof(charge::MeasurementFrame));
charge_task_start(mailbox, cfg);
// zadanie pomiarowe:  xQueueOverwrite(mailbox, &frame);
// WWW / MQTT:         charge::ChargerSummary s = charge_get_summary();
```

Tak robi to [`src/main.cpp`](../../src/main.cpp). Zadanie pomiarowe jest w `src/measurement_task.cpp`, a w trybie symulacji zastępuje je `src/simulated_cells.cpp`. Prośby `request_power_cut` i `request_presence_probe` obsługuje `src/relay.cpp`.
