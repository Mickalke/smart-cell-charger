#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "stan.h"


//Tematy do zasubskrybowania 
#define TEMAT_Battery_voltage "charger/napiecie/akumulator"
#define TEMAT_Typ_filtra "charger/filtr/typ"
#define TEMAT_Przekaznik "charger/przekaznik"       //"0"/"off" wyłącza ładowanie, "1"/"on" włącza

//Tematy publikowane
#define TEMAT_Imu "charger/imu"                     //JSON z kątami co okres_publikacji_imu
#define TEMAT_Stan_przekaznika "charger/przekaznik/stan"

void mqtt_start();
extern TaskHandle_t mqtt;
