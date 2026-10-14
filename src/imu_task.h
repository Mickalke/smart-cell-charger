#pragma once

// Zadanie IMU (MPU6050) co 100 ms: wykrywanie przewrócenia ładowarki.
void imu_task_start();

// true, gdy przechylenie przekracza 30° dłużej niż 2 s.
bool imu_tipped();
