#include "imu_task.h"

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cmath>

#include "pins.h"

namespace {

constexpr uint32_t kPeriodMs = 100;
constexpr float kMaxTiltDeg = 30.0f;
constexpr uint32_t kTipHoldMs = 2000;

std::atomic<bool> g_tipped{false};

// TODO: odczyt MPU6050 po I²C (adres 0x68), kalibracja i filtrowanie.
// Zwraca przyspieszenie w g; na razie udaje, że ładowarka stoi poziomo.


// Kąt między osią Z czujnika a pionem.
float tilt_deg(float ax, float ay, float az) {
  const float norm = std::sqrt(ax * ax + ay * ay + az * az);
  if (norm < 0.1f) return 0.0f;
  float c = az / norm;
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return std::acos(c) * 180.0f / 3.14159265f;
}

void imu_task(void*) {
  bool tilted = false;
  uint32_t tilted_since = 0;
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kPeriodMs));
    float ax, ay, az;
    if (!read_accel(ax, ay, az)) continue;

    const uint32_t now = millis();
    if (tilt_deg(ax, ay, az) > kMaxTiltDeg) {
      if (!tilted) {
        tilted = true;
        tilted_since = now;
      }
    } else {
      tilted = false;
    }
    // TODO: czy po postawieniu ładowarki ładowanie ma wrócić samo, czy po potwierdzeniu z WWW.
    g_tipped = tilted && now - tilted_since >= kTipHoldMs;
  }
}

}  // namespace

class IMU{
  private:
    float ax_ = 0.0f;
    float ay_ = 0.0f;
    float az_ = 0.0f;
    float maxTiltDeg_ = 30.0f;
    time_t lastUpdateTime_ = 0;
    time_t updateInterval_ = 100; // ms
    time_t lastTiltCheckTime_ = 0;
    time_t tiltCheckInterval_ = 100; // ms
    bool imuAlarm_ = false;
  public:
    float get_ax() {return ax_;};
    float get_ay() {return ay_;};
    float get_az() {return az_;};
    float get_maxTiltDeg() {return maxTiltDeg_;};
    time_t get_updateInterval() {return updateInterval_;};
    time_t get_tiltCheckInterval() {return tiltCheckInterval_;};
    bool get_imuAlarm() {return imuAlarm_;};
    float tilt_deg();
    bool tipped();
    String accelToString() {return String(ax_) + ","+String(ay_)+","+String(az_)};
    void checkTilt();
    void updateAccel();
}

float IMU::tilt_deg() {
  float ax = get_ax();
  float ay = get_ay();
  float az = get_az();
  const float norm = std::sqrt(ax * ax + ay * ay + az * az);
  if (norm < 0.1f) return 0.0f;
  float c = az / norm;
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return std::acos(c) * 180.0f / 3.14159265f;
}

bool IMU::tipped()
{
  return tilt_deg() > get_maxTiltDeg();
}

void IMU::checkTilt(){
    imuAlarm_ = tipped();
}

IMU::updateAccel()
{
  ax_ = 0.0f;
  ay_ = 0.0f;
  az_ = 1.0f;
}

void imu_task_start() {
  Wire.begin(kI2cSdaPin, kI2cSclPin);
  xTaskCreate(imu_task, "imu", 3072, nullptr, 3, nullptr);
}

IMU imu;
