#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "charge_config.h"
#include "charge_types.h"

// Zadanie FreeRTOS "logika ładowania" (co 1 s). Dane przychodzą jedną z dwóch dróg
// (druga kolejka = nullptr):
// - raw_queue: kopia surowych próbek (RawFrame) od zadania pomiarowego; zadanie samo
//   liczy z nich FIR, napięcie i prąd gniazd,
// - measurement_mailbox: gotowa charge::MeasurementFrame (tryb symulacji).
void charge_task_start(QueueHandle_t raw_queue, QueueHandle_t measurement_mailbox,
                       const charge::ChargeConfig& cfg = charge::ChargeConfig());

// Najnowszy wynik dla WWW / MQTT, bezpieczne z innych zadań.
charge::ChargerSummary charge_get_summary();

// Skasowanie błędu w gnieździe (np. przycisk na stronie WWW).
void charge_request_error_reset(int slot);
