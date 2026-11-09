# Wiedza

## Format stałoprzecinkowy Q16.16

Q16.16 to sposób zapisu liczby z ułamkiem w zwykłej zmiennej całkowitej (`int32_t`):

```
| 16 bitów: część całkowita | 16 bitów: część ułamkowa |
```

Zapisana liczba = rzeczywista wartość × 2^16 (65536).

### Przykład: 1234,5 mV

- zapis: 1234,5 × 65536 = **80 904 192** (to siedzi w `int32_t`)
- część całkowita: `q >> 16` = 1234
- ułamek: `q & 0xFFFF` = 32768, czyli 32768 / 65536 = 0,5

Rozdzielczość: 1/65536 mV ≈ 0,000015 mV.

### Po co

- ESP32-C3 nie ma sprzętowego FPU, więc `float` jest liczony programowo (wolno). Operacje na `int32_t` to jeden cykl.
- Wynik jest dokładny i powtarzalny, bez błędów zaokrągleń typowych dla floatów.
- Wygodne pod filtry FIR: mnożenie i dodawanie na liczbach całkowitych.

### Zasady liczenia

| Operacja | Jak |
|---|---|
| Dodawanie / odejmowanie | normalnie, `a + b` (ta sama skala) |
| Mnożenie dwóch Q16.16 | `(int64_t)a * b >> 16` (iloczyn ma skalę 2^32, trzeba go liczyć w `int64_t`) |
| Mnożenie przez zwykłą liczbę całkowitą | bez przesuwania, `a * 3` |
| Zamiana na mV | `q >> 16` (obcina ułamek) |
| Dwa miejsca po przecinku bez floatów | `((q & 0xFFFF) * 100) >> 16` |

Nazwa „Q” to notacja Qm.n: m bitów części całkowitej i n bitów ułamka.

### Jak to jest użyte w projekcie

> Uwaga: ta podsekcja opisuje starszą wersję kodu. Obecnie projekt używa formatu **Q8**, opisanego niżej w sekcji „Format Q8 w obecnym kodzie”.

- `Q_BITY = 16` w [src/main.cpp](src/main.cpp).
- `adc_raw_na_mv_q16()` liczy `coeff_a * raw + (coeff_b << 16)` ze współczynników kalibracji eFuse. `coeff_a` jest już przeskalowany o 2^16, więc pominięcie dzielenia zostawia część ułamkową (`esp_adc_cal_raw_to_voltage` ją obcina).
- Próbki trafiają do `probki_mv_q16[kanal][probka]`.
- Zakres: 4095 × `coeff_a` ≈ 2·10⁸, a `int32_t` mieści ≈ 2,1·10⁹, więc się mieści.
- W filtrze FIR akumulator iloczynów musi być `int64_t`.

## Format Q8 w obecnym kodzie

- `Q_FRAC = 8` w [include/odczyt_adc.h](include/odczyt_adc.h), czyli 8 bitów ułamka. Wartość w `int32_t` = mV × 256.
- Rozdzielczość: 1/256 mV ≈ 0,004 mV, co w zupełności wystarcza przy ADC o rozdzielczości ~0,5–1 mV.
- Próbki z ADC są w kolejce jako całe mV w `uint16_t` (`PaczkaProbek`, 16 × 150 × 2 B = 4,8 KB). Ułamek pojawia się dopiero w filtrze, bo uśrednianie wielu próbek daje dokładność lepszą niż 1 mV.
- Każdy filtr (FIR, średnia, mediana) zwraca wynik w tym samym formacie: mV w Q8. Dzięki temu dalsza część (dzielnik napięcia, MQTT) nie musi wiedzieć, który filtr był użyty.
- Zamiana na mV: `wynik >> Q_FRAC` (obcina) albo `wynik / 256.0f` przy wyświetlaniu.

## Filtry

Wybór filtra: `enum class Filtr { FIR, SREDNIA, MEDIANA }` w [include/config.h](include/config.h). Po starcie działa `domyslny_filtr`, a w trakcie pracy można go zmienić przez MQTT (patrz niżej).

Średnia i mediana pomijają pierwsze `ile_probek_bledu` (50) próbek z każdego kanału, bo zaraz po przełączeniu multipleksera napięcie jeszcze się ustala. Liczą więc z ostatnich 100 próbek.

### Średnia arytmetyczna

Suma próbek podzielona przez ich liczbę. W Q8:

```cpp
return (int32_t)(((suma << Q_FRAC) + n / 2) / n);
```

- `suma << Q_FRAC` przesuwa sumę do Q8 **przed** dzieleniem. Gdyby najpierw podzielić, a potem przesunąć, ułamek by zginął.
- `+ n / 2` zaokrągla do najbliższej wartości zamiast obcinać.
- `suma` jest w `uint64_t`, żeby nie przepełnić się po przesunięciu przy większej liczbie próbek.

Wada: jedna bardzo zła próbka (szpilka, zakłócenie) przesuwa cały wynik.

### Mediana

Mediana to wartość środkowa po posortowaniu próbek. Jest odporna na szpilki: nawet kilka skrajnie złych próbek ląduje na końcach posortowanej listy i nie wpływa na środek.

Przykład dla 5 próbek `[1201, 1199, 3300, 1200, 1202]` (3300 to zakłócenie):
- posortowane: `[1199, 1200, 1201, 1202, 3300]`
- mediana: **1201** (średnia dałaby 1620, czyli kompletnie zły wynik)

Kod krok po kroku ([src/tasks/filtry.cpp](src/tasks/filtry.cpp), `oblicz_mediane()`):

```cpp
constexpr int n = ile_probek - ile_probek_bledu;          // 100 próbek
uint16_t kopia[n];
memcpy(kopia, probki + ile_probek_bledu, sizeof(kopia));
```

1. **Kopia.** Szukanie mediany przestawia elementy tablicy, a oryginalnej paczki nie wolno ruszać. Kopia to 100 × 2 B = 200 B na stosie taska.

```cpp
uint16_t *srodek = kopia + n / 2;                         // wskaźnik na element nr 50
std::nth_element(kopia, srodek, kopia + n);
int32_t gorna = *srodek;
```

2. **`std::nth_element`** to częściowe sortowanie. Po nim:
   - na pozycji `srodek` stoi dokładnie ta wartość, która stałaby tam po pełnym sortowaniu,
   - wszystko na lewo jest ≤ niej, wszystko na prawo ≥ niej, ale obie strony **nie są** posortowane.

   Średnio działa w czasie O(n), a pełne sortowanie w O(n log n). Nie potrzebujemy całej posortowanej tablicy, tylko jednej wartości.

```cpp
if (n % 2) return gorna << Q_FRAC;
```

3. **Nieparzysta liczba próbek:** jest jeden środkowy element, to od razu mediana. `<< Q_FRAC` zamienia ją na Q8.

```cpp
int32_t dolna = *std::max_element(kopia, srodek);
return ((dolna + gorna) << Q_FRAC) / 2;
```

4. **Parzysta liczba próbek (u nas 100):** środek wypada między elementem nr 49 a nr 50, więc mediana to ich średnia.
   - `gorna` = element nr 50 (mamy go z kroku 2).
   - Element nr 49 to **największa** wartość w lewej połowie, bo po `nth_element` lewa połowa zawiera same mniejsze lub równe wartości. Wystarczy więc `std::max_element` na lewej połowie (O(n)), bez sortowania.
   - Przesunięcie do Q8 jest **przed** dzieleniem przez 2, więc połówka mV (np. średnia z 1200 i 1201 = 1200,5) nie ginie.

Wada mediany: wynik ma rozdzielczość pojedynczej próbki (albo połówki), więc szum nie jest wygładzany tak dobrze jak w średniej. Dobrze sprawdza się przy szpilkach, gorzej przy równomiernym szumie.

### Kiedy który

| Filtr | Szpilki/zakłócenia | Szum równomierny | Koszt |
|---|---|---|---|
| FIR | średnio | najlepiej (tłumi wybrane częstotliwości) | 51 mnożeń na kanał |
| Średnia | źle | dobrze | 100 dodawań |
| Mediana | najlepiej | średnio | kopia + `nth_element` |

## Zmiana filtra przez MQTT i `std::atomic`

Temat **`charger/filtr/typ`**, payload `fir`/`0`, `srednia`/`1` albo `mediana`/`2`. Obsługa w `onConnectionEstablished()` w [src/tasks/mqtt.cpp](src/tasks/mqtt.cpp). Po restarcie wraca `domyslny_filtr`.

Zmienna z typem filtra:

```cpp
std::atomic<Filtr> rodzaj_filtru{domyslny_filtr};
```

### Po co `std::atomic`

Ze zmiennej korzystają **dwa różne taski FreeRTOS**:
- task MQTT ją **zapisuje**, gdy przyjdzie wiadomość,
- task filtru ją **czyta** przy każdej paczce.

Taski mogą się przełączyć w dowolnym momencie (wywłaszczanie). Zwykła zmienna współdzielona między taskami to w C++ *data race*, czyli zachowanie niezdefiniowane. Kompilator może na przykład trzymać jej wartość w rejestrze i nigdy nie zauważyć zmiany z innego taska.

`std::atomic` gwarantuje, że:
- odczyt i zapis są **niepodzielne**: nikt nie zobaczy „połowy” zapisu,
- zmiana z jednego taska jest **widoczna** w drugim, bo kompilator nie może jej schować w rejestrze ani przestawić.

Na ESP32-C3 (32-bitowy RISC-V) `atomic` dla małego typu, jak ten enum, jest *lock-free*: kompiluje się do zwykłych instrukcji load/store z barierami, bez mutexa. Jest więc praktycznie darmowy.

Dlaczego nie mutex? Dla jednej małej zmiennej to przesada. Mutex ma sens, gdy trzeba chronić kilka powiązanych wartości naraz albo większą strukturę.

Dlaczego nie `volatile`? `volatile` wymusza odczyt z pamięci, ale nie gwarantuje niepodzielności ani kolejności operacji między wątkami. Do synchronizacji tasków właściwym narzędziem jest `atomic`.

### Odczyt raz na paczkę

```cpp
Filtr typ = rodzaj_filtru.load();
```

Task filtru czyta typ **raz** na początku przetwarzania paczki i przekazuje go do `filtruj()`. Gdyby czytał go osobno dla każdego kanału, wiadomość MQTT przychodząca w trakcie mogłaby sprawić, że część kanałów z tej samej serii przejdzie przez inny filtr niż reszta.

## `onConnectionEstablished()`: skąd jest wywoływana

W kodzie projektu nikt jej nie wywołuje. Robi to biblioteka EspMQTTClient: deklaruje `void onConnectionEstablished();` i podpina ją jako callback, a `client.loop()` wywołuje ją po połączeniu z Wi-Fi i brokerem, **także po każdym ponownym połączeniu**. Dlatego subskrypcje są właśnie w niej: po zerwaniu połączenia zostaną odnowione.

Nazwa musi być dokładnie taka, bo linker szuka tego symbolu. Inną nazwę trzeba ustawić przez `client.setOnConnectionEstablishedCallback(...)`.

## ESP-IDF i wersja frameworka

**ESP-IDF** to oficjalny SDK od Espressif (sterowniki, FreeRTOS, Wi-Fi). Arduino dla ESP32 to nakładka na niego.

| Arduino-ESP32 | ESP-IDF | Kalibracja ADC |
|---|---|---|
| 2.0.x | 4.4 | `esp_adc_cal.h` |
| 3.x | 5.x | `esp_adc/adc_cali.h`, `adc_oneshot.h` (dokładniejsze `curve_fitting` na C3) |

Projekt jest na **Arduino 3.2.1 / ESP-IDF 5.4**. Standardowa platforma `espressif32` w PlatformIO daje tylko Arduino 2.x, dlatego w [platformio.ini](platformio.ini) jest platforma **pioarduino** przypięta do konkretnego wydania (`54.03.21`). Nowsze wydania (55.x) wymagają nowszego PlatformIO Core.

Po przejściu na Arduino 3.x flash wzrósł z ~61% do ~80% partycji aplikacji (1,25 MB). Przy OTA każda wersja firmware musi się w niej zmieścić.

### Problemy przy przejściu i rozwiązania

- **Brak kompilatora `riscv32-esp-elf-g++`.** pioarduino pobiera kompilator (~300 MB) przez `idf_tools.py` z limitem 300 s i wycisza błędy. Przy wolnym łączu pobieranie nie zdąży. Instalator nie działa też, jeśli build jest uruchamiany z Git Bash/MSYS. Trzeba budować z PowerShella, cmd albo przycisku PlatformIO w VS Code.
- **esptool: `get_metavar() missing ... 'ctx'`.** esptool 5.0 wymaga pakietu Pythona `click<8.2`. Naprawa (na każdym komputerze, w środowisku PlatformIO):

  ```
  %USERPROFILE%\.platformio\penv\Scripts\python.exe -m pip install "click<8.2"
  ```

- **EspMQTTClient: `'WiFi' was not declared`.** W Arduino 3.x `WiFiClient.h` nie wciąga już `WiFi.h`. Biblioteka jest skopiowana do [lib/EspMQTTClient/](lib/EspMQTTClient/) z dopisanym `#include <WiFi.h>`, a w `lib_deps` zostało tylko `PubSubClient`. Ten folder musi być w gicie.
- **Ostrzeżenie o Long Path Support.** Nie blokuje builda. Można je wyłączyć, włączając długie ścieżki w Windows (PowerShell jako administrator, potem restart):

  ```
  New-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name 'LongPathsEnabled' -Value 1 -PropertyType DWORD -Force
  ```
