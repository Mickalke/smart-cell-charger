#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


//Tematy do zasubskrybowania 
#define TEMAT_Battery_voltage "charger/napiecie/akumulator"

void mqtt_start();
extern TaskHandle_t mqtt;
