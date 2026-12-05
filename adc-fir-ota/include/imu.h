#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include <atomic>
#include "config.h"

//Ostatni odczyt MPU6050 po kalibracji i filtrowaniu
struct DaneImu {
    float ax, ay, az;     //Przyspieszenie [g]
    float gx, gy, gz;     //Prędkość kątowa [°/s], bez offsetu z kalibracji
    float roll, pitch;    //Kąty z filtru komplementarnego [°]
    float przechyl;       //Kąt między osią Z a pionem [°]
    float temperatura;    //[°C]
    String accelToString() const {
        return String(ax) + "," + String(ay) + "," + String(az);
    }
};
extern QueueHandle_t QueueImu;
extern TaskHandle_t imu;
extern std::atomic<bool> imu_ok;          //false gdy MPU6050 nie odpowiada
extern std::atomic<bool> imu_przewrocona; //Przechył > max_kat_przechylu dłużej niż czas_przechylu
extern std::atomic<bool> imu_przegrzana;  //Temperatura > max_temperatura, kasowane poniżej temperatura_powrotu

void imu_start();
DaneImu imu_dane();
