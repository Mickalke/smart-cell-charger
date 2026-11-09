#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#ifndef SIMULATED_CELLS
#define SIMULATED_CELLS 0
#endif
#ifndef SIM_SPEEDUP
#define SIM_SPEEDUP 10
#endif

// Tryb symulacji (środowisko esp32c3-sim): zamiast zadania pomiarowego model 8 ogniw
// z TP4056 (lib/CellSim), czas płynie SIM_SPEEDUP razy szybciej. Pozwala rozwijać
// WWW, MQTT i logikę przekaźnika bez sprzętu.
void simulated_cells_start(QueueHandle_t measurement_mailbox);
