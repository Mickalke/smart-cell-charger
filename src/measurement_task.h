#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Zadanie pomiarowe: tylko odczyt. Co 200 ms następny kanał multipleksera, seria surowych
// odczytów ADC do bufora; co 1 s kopia całego bufora (RawFrame) trafia przez
// xQueueOverwrite do każdej kolejki z listy (każda o długości 1, element sizeof(RawFrame)).
void measurement_task_start(const QueueHandle_t* subscribers, int count);
