#pragma once
#include <atomic>

//Komendy z portu szeregowego (pio device monitor / skrypt narzedzia/widmo.py), "pomoc" wypisuje listę
extern std::atomic<bool> logi_wlaczone; //false na czas zrzutu, żeby logi nie mieszały się z próbkami

void konsola_start();
