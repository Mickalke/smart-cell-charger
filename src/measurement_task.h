#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Zadanie pomiarowe: multiplekser → ADC → filtr FIR → co 1 s ramka do kolejki
// (charge::MeasurementFrame przez xQueueOverwrite).
void measurement_task_start(QueueHandle_t measurement_mailbox);
