#pragma once

// Zadanie IMU (MPU6050) co 100 ms: wykrywanie przewrócenia ładowarki.
void startIMUTask();

void imu_task(void*);


class IMU;