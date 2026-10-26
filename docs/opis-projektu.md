# Inteligentna ładowarka do ogniw 18650

**Przedmiot:** Zaawansowane zastosowania układów mikroprocesorowych (ZZUM)\
**Uczelnia:** AGH, Wydział Elektrotechniki, Automatyki, Informatyki i Inżynierii Biomedycznej\
**Kierunek:** Automatyka i Robotyka, specjalność Komputerowe Systemy Sterowania\
**Zespół:** Michał Floras (416187), Grzegorz Kapusta (415062), Mateusz Szwaja (414755)

## Cel projektu

Zbudować ładowarkę ośmiu ogniw Li-ion 18650, która nie tylko ładuje ogniwa, ale też na bieżąco mierzy napięcie i prąd w każdym gnieździe, rozpoznaje fazę ładowania, szacuje stan naładowania i pojemność ogniwa, a w razie zagrożenia sama odcina zasilanie. Dane mają być dostępne na żywo na stronie WWW i przez MQTT.

## Główne założenia

- 8 niezależnych gniazd, ładowanie CC/CV do 4,2 V prądem do 1 A z gotowych modułów TP4056 z zabezpieczeniem DW01.
- Pomiar 16 sygnałów (napięcie i prąd każdego gniazda) jednym wejściem ADC przez multiplekser analogowy 16:1, z cyfrowym filtrem FIR dla każdego kanału.
- Bezpieczeństwo na kilku poziomach: sprzętowe DW01, programowy limit czasu i próg 4,25 V, odcięcie przekaźnikiem po przechyleniu urządzenia o ponad 30° przez 2 s.
- Elektronika sterująca ma osobne zasilanie, więc po odcięciu ładowania pomiary i strona WWW działają dalej.
- Oprogramowanie podzielone na zadania FreeRTOS, a logika ładowania niezależna od sprzętu i testowana na komputerze.

## Krótki opis

Zasilacz 5 V zasila moduły TP4056 przez przekaźnik. Napięcie ogniwa trafia przez dzielnik 1:2, a prąd ładowania jako napięcie pinu PROG na multiplekser CD74HC4067, który ESP32-C3 przełącza co 200 ms. Próbki z ADC są filtrowane filtrem FIR i przekazywane do logiki ładowania. Ta co sekundę wykrywa obecność ogniw, ustala fazę (wstępne, CC, CV, naładowane, błąd), liczy czas ładowania, wprowadzony ładunek w mAh, stan naładowania w procentach i szacowaną pojemność. Czujnik MPU6050 pilnuje położenia ładowarki. Wyniki widać na stronie WWW hostowanej na ESP32-C3, trafiają też na serwer przez MQTT, a z poziomu strony można wyłączyć ładowanie. Całość mieści się w obudowie z gniazdami na ogniwa wydrukowanej w 3D.

## Zespół i podział obowiązków

| Osoba | Sprzęt | Oprogramowanie | Komunikacja i wykonanie |
|---|---|---|---|
| Michał Floras | sterowanie multiplekserem (S0–S3, kanały C0–C15) | logika ładowania: fazy, czas, mAh, SoC, pojemność, wykrywanie ogniw; zabezpieczenia programowe | dokumentacja, grafika, README; montaż płytki |
| Grzegorz Kapusta | tor pomiarowy: dzielniki, pomiar prądu z PROG, kalibracja ADC | zadanie pomiaru i filtr FIR dla 8 gniazd; sterowanie przekaźnikiem | MQTT; obudowa |
| Mateusz Szwaja | IMU MPU6050: kalibracja i filtrowanie | zadanie IMU, odłączanie zasilania po przechyleniu; dobór współczynników FIR | strona WWW; montaż płytki |

Wspólnie: testy integracyjne całego toru i harmonogram prac.

## Najważniejsze podzespoły

**Sprzęt:** ESP32-C3 (DevKit / SuperMini), 8 × moduł TP4056 z DW01, multiplekser CD74HC4067, 4 × N-MOSFET (konwersja poziomów 3,3 V → 5 V), rezystory 100 kΩ i 10 kΩ (dzielniki, separacja PROG), moduł przekaźnika 5 V o stykach > 10 A, IMU MPU6050 (GY-521), zasilacz 5 V min. 10 A, obudowa z gniazdami (druk 3D), płytka uniwersalna i złącza.

**Oprogramowanie:** VS Code + PlatformIO (platforma pioarduino), framework Arduino / ESP-IDF, FreeRTOS (zadania: pomiar + FIR, logika ładowania, przekaźnik, IMU, komunikacja), serwer WWW na ESP32-C3, klient MQTT, Unity do testów logiki na komputerze, tryb symulacji ogniw do pracy bez sprzętu.
