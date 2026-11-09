#include <Arduino.h>

#include "charge_task.h"
#include "comm_task.h"
#include "imu_task.h"
#include "measurement_task.h"
#include "relay.h"
#include "simulated_cells.h"
#include "server_task.h"

void setup() {
  Serial.begin(115200);
  relay_init();  // najpierw rozewrzeć przekaźnik, zanim cokolwiek zacznie ładować

  // Najnowsza ramka pomiarowa; nadpisywana, więc logika zawsze dostaje świeże dane.
  QueueHandle_t mailbox = xQueueCreate(1, sizeof(charge::MeasurementFrame));

  charge::ChargeConfig cfg;
#if SIMULATED_CELLS
  // Czas symulacji płynie szybciej, więc odstępy między ramkami są dłuższe.
  cfg.max_sample_gap_s *= SIM_SPEEDUP;
  cfg.probe_interval_s *= SIM_SPEEDUP;
  simulated_cells_start(mailbox);
#else
  measurement_task_start(mailbox);
#endif

  charge_task_start(mailbox, cfg);
  imu_task_start();
  relay_task_start();
  comm_task_start();
}

// Wszystko działa w zadaniach FreeRTOS, pętla Arduino nie jest potrzebna.
void loop() { vTaskDelete(nullptr); }
