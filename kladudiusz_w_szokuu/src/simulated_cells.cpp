#include "simulated_cells.h"

#if SIMULATED_CELLS

#include <freertos/task.h>

#include "relay.h"
#include "sim_scenario.h"

namespace {

QueueHandle_t g_mailbox = nullptr;
SimScenario g_scenario;

void sim_task(void*) {
  TickType_t last_wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000));
    charge::MeasurementFrame frame;
    g_scenario.advance(SIM_SPEEDUP, relay_chargers_powered(), frame);
    xQueueOverwrite(g_mailbox, &frame);
  }
}

}  // namespace

void simulated_cells_start(QueueHandle_t measurement_mailbox) {
  g_mailbox = measurement_mailbox;
  xTaskCreate(sim_task, "sim", 4096, nullptr, 4, nullptr);
}

#endif
