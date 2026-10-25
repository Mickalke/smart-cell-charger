#include <Arduino.h>

#include "adc_dsp.h"
#include "charge_task.h"
#include "comm_task.h"
#include "imu_task.h"
#include "measurement_task.h"
#include "raw_frame.h"
#include "relay.h"
#include "simulated_cells.h"

void setup() {
  Serial.begin(115200);
  relay_init();  // najpierw rozewrzeć przekaźnik, zanim cokolwiek zacznie ładować

  charge::ChargeConfig cfg;
#if SIMULATED_CELLS
  // Model ogniw podaje gotowe ramki; czas symulacji płynie szybciej, więc odstępy
  // między ramkami są dłuższe.
  QueueHandle_t mailbox = xQueueCreate(1, sizeof(charge::MeasurementFrame));
  cfg.max_sample_gap_s *= SIM_SPEEDUP;
  cfg.probe_interval_s *= SIM_SPEEDUP;
  simulated_cells_start(mailbox);
  charge_task_start(nullptr, mailbox, cfg);
  comm_task_start(nullptr);
#else
  // Każde zadanie, które potrzebuje pomiarów, ma własną kolejkę z kopią surowych próbek.
  // Długość 1 i xQueueOverwrite: zawsze najnowsza kopia.
  adc_dsp_init();
  QueueHandle_t raw_for_charge = xQueueCreate(1, sizeof(RawFrame));
  QueueHandle_t raw_for_comm = xQueueCreate(1, sizeof(RawFrame));
  const QueueHandle_t subscribers[] = {raw_for_charge, raw_for_comm};
  measurement_task_start(subscribers, 2);
  charge_task_start(raw_for_charge, nullptr, cfg);
  comm_task_start(raw_for_comm);
#endif

  imu_task_start();
  relay_task_start();
}

// Wszystko działa w zadaniach FreeRTOS, pętla Arduino nie jest potrzebna.
void loop() { vTaskDelete(nullptr); }
