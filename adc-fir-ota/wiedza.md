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

- `Q_BITY = 16` w [src/main.cpp](src/main.cpp).
- `adc_raw_na_mv_q16()` liczy `coeff_a * raw + (coeff_b << 16)` ze współczynników kalibracji eFuse. `coeff_a` jest już przeskalowany o 2^16, więc pominięcie dzielenia zostawia część ułamkową (`esp_adc_cal_raw_to_voltage` ją obcina).
- Próbki trafiają do `probki_mv_q16[kanal][probka]`.
- Zakres: 4095 × `coeff_a` ≈ 2·10⁸, a `int32_t` mieści ≈ 2,1·10⁹, więc się mieści.
- W filtrze FIR akumulator iloczynów musi być `int64_t`.
