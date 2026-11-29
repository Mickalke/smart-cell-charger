#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "config.h"
#include "imu.h"
#include "filtry.h"

struct StanLadowarki {
    WynikiFiltru wyniki;
    bool ma_wyniki;
    uint32_t wyniki_ts;
    DaneImu imu;
    bool ma_imu;
    uint32_t imu_ts;
};

void stan_start();
StanLadowarki stan_pobierz();