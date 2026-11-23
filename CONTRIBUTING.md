# Jak pracujemy

## Gałęzie

- `main` zawsze się kompiluje i przechodzi testy. Nie wypychamy na nią bezpośrednio.
- Każde zadanie to krótka gałąź od aktualnego `main`, nazwana `<obszar>/<krótki-opis>`:

  | Obszar | Przykład |
  |---|---|
  | `pomiar` | `pomiar/filtr-fir` |
  | `ladowanie` | `ladowanie/limit-czasu` |
  | `imu` | `imu/kalibracja` |
  | `www` | `www/strona-gniazd` |
  | `mqtt` | `mqtt/publikowanie-pomiarow` |
  | `przekaznik` | `przekaznik/odciecie-po-przechyleniu` |
  | `docs` | `docs/raport-zajecia-3` |
  | `sprzet` | `sprzet/obudowa` |

- Gałąź żyje kilka dni, nie cały semestr. Po scaleniu ją usuwamy.
- Nie zakładamy gałęzi na osobę. Podział na osoby wynika z obszarów w kodzie (każde zadanie FreeRTOS w osobnym pliku) i z pliku [`.github/CODEOWNERS`](.github/CODEOWNERS).

## Krok po kroku

```bash
git switch main
git pull
git switch -c pomiar/filtr-fir
```

Praca, commity, a potem:

```bash
pio test -e native
pio run -e esp32c3
git push -u origin pomiar/filtr-fir
```

Na GitHubie otwórz pull request do `main`. Właściciel zmienianych plików (CODEOWNERS) dostanie prośbę o przegląd. Po akceptacji scal przez **Squash and merge**.

Jeśli `main` w międzyczasie się zmienił:

```bash
git switch pomiar/filtr-fir
git pull origin main
```

## Commity

- Po polsku, w trybie rozkazującym albo jako krótki opis zmiany: „Filtr FIR rzędu 40 dla 8 gniazd”.
- Jeden commit = jedna logiczna zmiana. Pierwsza linia do ok. 70 znaków.

## Gdzie co trafia

| Folder | Zawartość |
|---|---|
| `src/` | firmware ESP32-C3, jedno zadanie FreeRTOS na plik |
| `lib/` | biblioteki niezależne od sprzętu, z testami w `test/` |
| `prototypes/` | osobne projekty PlatformIO do sprawdzania pomysłów na sprzęcie |
| `docs/img/` | grafiki do README |
| `docs/raporty/` | raporty z zajęć w PDF, nazwane `zajecia-NN-temat.pdf` |

Hasła i dane sieci Wi-Fi trzymamy w plikach `secret.h`, które są w `.gitignore`. Nigdy nie commitujemy ich do repozytorium.
