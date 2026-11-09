#include "imu_task.h"
#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cmath>

#include "pins.h"

namespace {

constexpr uint32_t kPeriodMs = 100; // okres odświeżania danych z IMU
constexpr uint32_t kTipHoldMs = 2000; // czas, po którym przechylenie jest uznawane za alarm
constexpr uint8_t kMpuAddr = 0x68; // adres MPU6050, pin AD0 do masy
constexpr uint8_t kRegPwrMgmt1 = 0x6B; // rejestr zasilania i zegara, bit 6 = SLEEP
constexpr uint8_t kRegConfig = 0x1A; // rejestr konfiguracji DLPF (Digital Low Pass Filter)
constexpr uint8_t kRegAccelConfig = 0x1C; // rejestr konfiguracji akcelerometru, bity 3..4 = zakres (00 = ±2g)
constexpr uint8_t kRegAccelXoutH = 0x3B; // rejestr danych akcelerometru, 6 bajtów: XH, XL, YH, YL, ZH, ZL
constexpr float kLsbPerG = 16384.0f;  // zakres ±2g
constexpr float kFilterAlpha = 0.0f;  // 0..1, mniejsze = silniejsze wygładzanie

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(kMpuAddr); // adres MPU6050, początek transmisji
  Wire.write(reg); // rejestr docelowy
  Wire.write(val); // wartość do zapisania
  return Wire.endTransmission() == 0; // zakończenie transmisji, true = OK
}

}  // namespace

class IMU {
 private:
  float ax_ = 0.0f; // przyspieszenie w osi X, w g
  float ay_ = 0.0f; // przyspieszenie w osi Y, w g
  float az_ = 1.0f; // przyspieszenie w osi Z, w g, oczekiwane +1 g w pionie
  float offX_ = 0.0f; // offset kalibracyjny w osi X, w g
  float offY_ = 0.0f; // offset kalibracyjny w osi Y, w g
  float offZ_ = 0.0f; // offset kalibracyjny w osi Z, w g
  float maxTiltDeg_ = 30.0f; // maksymalny kąt przechylenia, w stopniach
  bool initialized_ = false; // czy czujnik został zainicjalizowany i skalibrowany
  bool tipping_ = false; // czy czujnik jest w stanie przechylenia
  uint32_t tipSince_ = 0; // czas rozpoczęcia przechylenia, w ms
  std::atomic<bool> imuAlarm_{false}; // czy wystąpił alarm przechylenia, dostępny z innych zadań

  bool readRaw(float& x, float& y, float& z); // odczyt surowych danych z akcelerometru, w g

 public:
  float get_ax() const { return ax_; } // przyspieszenie w osi X, w g
  float get_ay() const { return ay_; } // przyspieszenie w osi Y, w g
  float get_az() const { return az_; } // przyspieszenie w osi Z, w g
  float get_maxTiltDeg() const { return maxTiltDeg_; } // maksymalny kąt przechylenia, w stopniach
  bool get_imuAlarm() const { return imuAlarm_; } // czy wystąpił alarm przechylenia, dostępny z innych zadań
  String accelToString() const {
    return String(ax_) + "," + String(ay_) + "," + String(az_);
  }

  bool begin(); // inicjalizacja czujnika, zwraca true jeśli OK
  void calibrate(int samples = 100); // kalibracja czujnika, pobiera określoną liczbę próbek, aby ustalić offsety
  bool updateAccel(); // odczyt i wygładzenie danych z akcelerometru, zwraca true jeśli OK
  float tilt_deg() const; // kąt między osią Z czujnika a pionem, w stopniach
  bool tipped() const; // czy czujnik jest przechylony powyżej maksymalnego kąta, w stopniach
  void checkTilt(); // sprawdzenie stanu przechylenia i aktualizacja alarmu, wywoływane w zadaniu co 100 ms
};

bool IMU::begin() {
  if (!writeReg(kRegPwrMgmt1, 0x00)) return false;  // wybudzenie z trybu SLEEP
  writeReg(kRegConfig, 0x03);                       // DLPF = 3, bandwidth 44 Hz, delay 4.9 ms
  writeReg(kRegAccelConfig, 0x00);                  // zakres ±2g
  delay(50);
  return true;
}

// Kalibracja: ładowarka ma stać poziomo i nieruchomo.
void IMU::calibrate(int samples) {
  float sx = 0, sy = 0, sz = 0; // sumy przyspieszeń w g
  int n = 0; // liczba próbek, które udało się odczytać
  float x, y, z; // przyspieszenia w g
  //kalibrowanie
  for (int i = 0; i < samples; ++i) {
    if (readRaw(x, y, z)) {
      sx += x;
      sy += y;
      sz += z;
      ++n;
    }
    delay(5);
  }
  if (n == 0) return;
  //średnia z próbek, w g
  offX_ = sx / n; // offset w osi X, w g
  offY_ = sy / n; // offset w osi Y, w g
  offZ_ = sz / n - 1.0f; // offset w osi Z, w g, oczekiwane +1 g w pionie
  ax_ = ay_ = 0.0f; // przyspieszenie w osi X i Y, w g
  az_ = 1.0f; //  przyspieszenie w osi Z, w g, oczekiwane +1 g w pionie
  initialized_ = true;
}

bool IMU::readRaw(float& x, float& y, float& z) {
  Wire.beginTransmission(kMpuAddr); // adres MPU6050, początek transmisji
  Wire.write(kRegAccelXoutH); // rejestr danych akcelerometru, 6 bajtów: XH, XL, YH, YL, ZH, ZL
  if (Wire.endTransmission(false) != 0) return false;  // zakończenie transmisji, false = błąd
  if (Wire.requestFrom(kMpuAddr, (uint8_t)6) != 6) return false; // odczyt 6 bajtów danych akcelerometru, false = błąd
  const int16_t rx = (Wire.read() << 8) | Wire.read(); // odczyt danych akcelerometru w osi X, w LSB
  const int16_t ry = (Wire.read() << 8) | Wire.read(); // odczyt danych akcelerometru w osi Y, w LSB
  const int16_t rz = (Wire.read() << 8) | Wire.read(); // odczyt danych akcelerometru w osi Z, w LSB
  x = rx / kLsbPerG; // konwersja na g poprzez podzielenie przez maksymalną wartość LSB na g (16384 dla ±2g)
  y = ry / kLsbPerG; // konwersja na g
  z = rz / kLsbPerG; // konwersja na g
  return true;
}

bool IMU::updateAccel() {
  float x, y, z;
  if (!readRaw(x, y, z)) return false; // odczyt danych z akcelerometru
  x -= offX_; // odejmowanie offsetu
  y -= offY_;
  z -= offZ_;
  if (!initialized_) {
    ax_ = x; // inicjalizacja przyspieszenia, w g
    ay_ = y;
    az_ = z;
    initialized_ = true;
  } else {
    ax_ += kFilterAlpha * (x - ax_); // wygładzanie przyspieszenia, w g
    ay_ += kFilterAlpha * (y - ay_); 
    az_ += kFilterAlpha * (z - az_); 
  }
  return true;
}

// Kąt między osią Z czujnika a pionem.
float IMU::tilt_deg() const {
  const float norm = std::sqrt(ax_ * ax_ + ay_ * ay_ + az_ * az_);
  if (norm < 0.1f) return 0.0f;
  float c = az_ / norm;
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return std::acos(c) * 180.0f / 3.14159265f;
}

bool IMU::tipped() const {
  return tilt_deg() > get_maxTiltDeg();
}

void IMU::checkTilt() {
  const uint32_t now = millis();
  if (tipped()) {
    if (!tipping_) {  // początek przechylenia
      tipping_ = true;
      tipSince_ = now;
    }
    if (now - tipSince_ >= kTipHoldMs) imuAlarm_ = true;
  } else {  // postawiona z powrotem
    tipping_ = false;
    imuAlarm_ = false;
  }
}

IMU imu;

namespace {

void imu_task(void*) {
  while (true) {
    imu.updateAccel();
    imu.checkTilt();
    vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
  }
}

}  // namespace

void startIMUTask() {
  Wire.begin(kI2cSdaPin, kI2cSclPin);
  if (imu.begin()) imu.calibrate();
  xTaskCreate(imu_task, "imu", 3072, nullptr, 3, nullptr);
}