#pragma once

#include <cstdint>

// Przekaźnik odcinający 5 V wszystkim modułom TP4056 i logika odłączania zasilania.
void relay_init();        // wywołać jako pierwsze: przekaźnik rozwarty
void relay_task_start();  // zadanie co 100 ms

bool relay_chargers_powered();
uint32_t relay_last_change_ms();  // do odrzucania kanałów zmierzonych przed przełączeniem
void relay_set_user_off(bool off);  // polecenie z WWW: wyłącz / włącz ładowanie
