# Inteligentna ładowarka do ogniw 18650 (ESP32-C3)

Firmware ładowarki 8 ogniw Li-Ion 18650 opartej na ESP32-C3, modułach TP4056 + DW01, multiplekserze CD74HC4067 (16:1), czujniku MPU6050 oraz przekaźniku odcinającym zasilanie 5 V.

## Struktura projektu

```text
.
├── platformio.ini          # konfiguracja PlatformIO (esp32-c3-devkitm-1 + testy native)
├── include/                # config.h, secrets_example.txt, nagłówki modułów
├── src/
│   ├── main.cpp            # inicjalizacja kolejek, Wi-Fi/OTA i start tasków FreeRTOS
│   └── tasks/              # odczyt_adc, filtry, ladowanie, imu, przekaznik, mqtt, konsola
├── lib/
│   ├── ChargeLogic/        # logika faz ładowania, SoC, pojemności, zabezpieczeń
│   ├── CellSim/            # model symulacyjny ogniw do testów
│   └── EspMQTTClient/      # lokalna kopia biblioteki z poprawką pod Arduino 3.x
├── test/
│   └── test_charge_logic/  # testy jednostkowe biblioteki ChargeLogic
├── tools/
│   └── widmo.py            # skrypt do zrzutu surowych próbek ADC i analizy widma
└── docs/                   # schematy, grafiki, raporty i notatki techniczne (wiedza.md)
```

## Okablowanie i mapowanie multipleksera

Jedno źródło prawdy to [`include/config.h`](include/config.h).

| Sygnał | Pin / Kanały | Uwagi |
|---|---|---|
| `SIG` multipleksera | `GPIO0` | ADC1_CH0 |
| `S0–S3` multipleksera | `GPIO21, 7, 6, 5` | przez konwertery na N-MOSFET (odwrócona logika, kompensowana programowo w `adres_mux_esp()`) |
| Napięcia gniazd 1–8 | `C8–C15` | kanały logiczne `0–7`, dzielnik napięcia 1:2 (100 kΩ / 100 kΩ) |
| Prądy gniazd 1–8 (`PROG`) | `C0–C7` | kanały logiczne `8–15`, przez rezystor 10 kΩ (`I = V_PROG / R_PROG × 1200`) |
| Przekaźnik 5 V | `GPIO10` | domyślnie rozwarty przy starcie |
| IMU MPU6050 | `SDA GPIO8`, `SCL GPIO9` | I²C 400 kHz, adres `0x68` |

## Kompilacja, wgrywanie i testy

Dane sieci Wi-Fi i brokera MQTT należy uzupełnić w `include/secrets.h` (wzór: [`include/secrets_example.txt`](include/secrets_example.txt)).

```bash
# Kompilacja firmware na ESP32-C3
pio run

# Wgranie na płytkę i podgląd portu szeregowego
pio run -t upload
pio device monitor

# Testy jednostkowe logiki ładowania na komputerze
pio test -e native
```

## Komendy w konsoli szeregowej (`pio device monitor`)

| Komenda | Działanie |
|---|---|
| `stan` | wypisuje tabelę stanu 8 gniazd z `ChargeLogic` |
| `przekaznik on/off` | ręczne załączenie / rozwarcie przekaźnika (zapamiętane w NVS po restarcie) |
| `logi on/off` | włączenie / wyciszenie okresowych logów pomiarów i IMU |
| `kanal <0-15>` | zatrzymuje multiplekser na jednym kanale i co 0,5 s wypisuje mV z ADC (`Enter` kończy) |
| `zrzut <kanal> [n] [fs]` | zrzut surowych próbek z jednego kanału do analizy widma |
| `prog <mV>` | ustawia próg odchylenia standardowego dla wykrywania braku ogniwa (`0` = wyłączone) |
| `kasuj <1-8>` | kasuje błąd w wybranym gnieździe |
| `pomoc` | lista dostępnych komend |

## Analiza widma (`tools/widmo.py`)

```bash
pip install pyserial numpy matplotlib
python tools/widmo.py zrzut --port /dev/cu.usbmodem101 --kanal 0 --n 4096 --fs 2000 --nazwa pusty
python tools/widmo.py porownaj pomiary/pusty_k0.csv pomiary/cc_k0.csv
```

Dodatkowe notatki techniczne (format stałoprzecinkowy Q8, filtry FIR/mediana, `std::atomic`, Arduino 3.x) znajdują się w [`docs/wiedza.md`](docs/wiedza.md).
