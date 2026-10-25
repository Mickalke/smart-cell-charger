#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "charge_config.h"
#include "charge_types.h"

// Zadanie FreeRTOS "logika ładowania" (co 1 s).
// measurement_mailbox: kolejka o długości 1 z charge::MeasurementFrame;
// zadanie pomiarowe wpisuje do niej najnowszą ramkę przez xQueueOverwrite().
void charge_task_start(QueueHandle_t measurement_mailbox,
                       const charge::ChargeConfig& cfg = charge::ChargeConfig());

// Najnowszy wynik dla WWW / MQTT, bezpieczne z innych zadań.
charge::ChargerSummary charge_get_summary();

// Skasowanie błędu w gnieździe (np. przycisk na stronie WWW).
void charge_request_error_reset(int slot);
