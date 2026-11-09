#!/usr/bin/env python3
"""Zrzut surowych próbek z ładowarki i ich widmo (FFT).

Zrzut z płytki (zamknij wcześniej pio device monitor, bo zajmuje port):
    python narzedzia/widmo.py zrzut --port COM5 --kanal 0 --n 4096 --fs 2000 --nazwa pusty

Porównanie zapisanych zrzutów na jednym wykresie:
    python narzedzia/widmo.py porownaj pomiary/pusty_k0.csv pomiary/cc_k0.csv pomiary/cv_k0.csv

Wymaga: pip install pyserial numpy matplotlib
"""
import argparse
import os
import sys
import time

import numpy as np


def zrzut_z_plytki(port, kanal, n, fs, timeout):
    import serial

    ser = serial.Serial()
    ser.port = port
    ser.baudrate = 115200
    ser.timeout = 1
    ser.dtr = False  # bez resetu ESP32-C3 przy otwarciu portu
    ser.rts = False
    ser.open()
    time.sleep(0.5)
    ser.reset_input_buffer()
    ser.write(f"zrzut {kanal} {n} {fs}\n".encode())

    meta, probki, w_trakcie = {}, [], False
    koniec = time.time() + timeout
    while time.time() < koniec:
        linia = ser.readline().decode(errors="ignore").strip()
        if not linia:
            continue
        if linia.startswith("ZRZUT_START"):
            meta = dict(p.split("=") for p in linia.split()[1:])
            probki, w_trakcie = [], True
        elif linia.startswith("ZRZUT_KONIEC") and w_trakcie:
            break
        elif w_trakcie and linia.isdigit():
            probki.append(int(linia))  # inne logi w trakcie są pomijane
        elif not w_trakcie:
            print("plytka:", linia)
    ser.close()

    if not meta or len(probki) != int(meta["n"]):
        sys.exit(f"Niepelny zrzut ({len(probki)} probek). Sprawdz port i czy monitor jest zamkniety.")
    return meta, np.array(probki, dtype=float)


def zapisz(sciezka, meta, mv):
    os.makedirs(os.path.dirname(sciezka) or ".", exist_ok=True)
    naglowek = " ".join(f"{k}={v}" for k, v in meta.items())
    np.savetxt(sciezka, mv, fmt="%.1f", header=naglowek)


def wczytaj(sciezka):
    with open(sciezka) as f:
        naglowek = f.readline().lstrip("# ").strip()
    meta = dict(p.split("=") for p in naglowek.split())
    return meta, np.loadtxt(sciezka)


def widmo(mv, fs):
    """Amplituda [mV] bez składowej stałej, okno Hanna."""
    x = mv - mv.mean()
    okno = np.hanning(len(x))
    amp = np.abs(np.fft.rfft(x * okno)) * 2 / okno.sum()
    f = np.fft.rfftfreq(len(x), 1 / fs)
    return f, amp


def opis(nazwa, meta, mv):
    fs = float(meta["fs"])
    f, amp = widmo(mv, fs)
    i = 1 + np.argmax(amp[1:])
    print(f"{nazwa}: kanal={meta['kanal']} n={len(mv)} fs={fs:.1f} Hz | "
          f"srednia={mv.mean():.1f} mV  odch={mv.std():.2f} mV  p2p={np.ptp(mv):.1f} mV | "
          f"najsilniejszy prazek {f[i]:.2f} Hz ({amp[i]:.2f} mV)")


def rysuj(zrzuty):
    import matplotlib.pyplot as plt

    fig, (ax_t, ax_f) = plt.subplots(2, 1, figsize=(11, 7))
    for nazwa, meta, mv in zrzuty:
        fs = float(meta["fs"])
        t = np.arange(len(mv)) / fs * 1000
        ax_t.plot(t, mv, lw=0.8, label=nazwa)
        f, amp = widmo(mv, fs)
        ax_f.semilogy(f[1:], amp[1:] + 1e-3, lw=0.8, label=nazwa)
    ax_t.set_xlabel("czas [ms]")
    ax_t.set_ylabel("napiecie [mV]")
    ax_f.set_xlabel("czestotliwosc [Hz]")
    ax_f.set_ylabel("amplituda [mV]")
    for ax in (ax_t, ax_f):
        ax.grid(True, alpha=0.3)
        ax.legend()
    fig.tight_layout()
    plt.show()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="tryb", required=True)

    z = sub.add_parser("zrzut", help="pobierz probki z plytki, zapisz CSV i pokaz widmo")
    z.add_argument("--port", required=True, help="np. COM5 albo /dev/ttyACM0")
    z.add_argument("--kanal", type=int, required=True, help="kanal multipleksera 0-15")
    z.add_argument("--n", type=int, default=4096)
    z.add_argument("--fs", type=int, default=1000, help="Hz, 0 = najszybciej")
    z.add_argument("--nazwa", default="zrzut", help="np. pusty, cc, cv, naladowane, bez_zasilania")
    z.add_argument("--katalog", default="pomiary")
    z.add_argument("--timeout", type=float, default=120)
    z.add_argument("--bez-wykresu", action="store_true")

    p = sub.add_parser("porownaj", help="widma kilku zapisanych CSV na jednym wykresie")
    p.add_argument("pliki", nargs="+")

    a = ap.parse_args()
    if a.tryb == "zrzut":
        meta, mv_pin = zrzut_z_plytki(a.port, a.kanal, a.n, a.fs, a.timeout)
        mv = mv_pin * float(meta.get("skala", 1))  # napiecie na ogniwie (po dzielniku)
        sciezka = os.path.join(a.katalog, f"{a.nazwa}_k{a.kanal}.csv")
        zapisz(sciezka, meta, mv)
        print("Zapisano", sciezka)
        opis(a.nazwa, meta, mv)
        if not a.bez_wykresu:
            rysuj([(a.nazwa, meta, mv)])
    else:
        zrzuty = []
        for s in a.pliki:
            meta, mv = wczytaj(s)
            nazwa = os.path.splitext(os.path.basename(s))[0]
            opis(nazwa, meta, mv)
            zrzuty.append((nazwa, meta, mv))
        rysuj(zrzuty)


if __name__ == "__main__":
    main()
