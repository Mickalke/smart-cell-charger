#pragma once

// Zadanie komunikacji: strona WWW i MQTT. Na razie wypisuje stan gniazd na port
// szeregowy i przyjmuje proste polecenia (patrz comm_task.cpp).
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// raw_queue: kopia surowych próbek (RawFrame) od zadania pomiarowego, np. do MQTT;
// nullptr w trybie symulacji.
void comm_task_start(QueueHandle_t raw_queue);
