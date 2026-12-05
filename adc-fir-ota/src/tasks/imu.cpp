#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "config.h"
#include "imu.h"
#include "konsola.h"


TaskHandle_t imu = NULL;
std::atomic<bool> imu_ok{false};
std::atomic<bool> imu_przewrocona{false};
std::atomic<bool> imu_przegrzana{false};



//Rejestry MPU6050
constexpr uint8_t REG_SMPLRT_DIV   = 0x19;
constexpr uint8_t REG_CONFIG       = 0x1A;
constexpr uint8_t REG_GYRO_CONFIG  = 0x1B;
constexpr uint8_t REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t REG_PWR_MGMT_1   = 0x6B;
constexpr uint8_t REG_WHO_AM_I     = 0x75;

//Zakresy: ±2 g i ±250 °/s
constexpr float LSB_NA_G = 16384.0f;
constexpr float LSB_NA_DPS = 131.0f;
constexpr float RAD_NA_DEG = 57.2957795f;


static bool zapisz_rejestr(uint8_t reg, uint8_t wartosc){
    Wire.beginTransmission(MPU_adres);
    Wire.write(reg);
    Wire.write(wartosc);
    return Wire.endTransmission() == 0;
}

static bool czytaj_rejestry(uint8_t reg, uint8_t *bufor, size_t ile){
    Wire.beginTransmission(MPU_adres);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(MPU_adres, (uint8_t)ile) != ile) return false;
    for (size_t i = 0; i < ile; i++) bufor[i] = Wire.read();
    return true;
}


static bool mpu_init(){
    uint8_t who = 0;
    if (!czytaj_rejestry(REG_WHO_AM_I, &who, 1)) return false;
    Serial.printf("MPU6050 WHO_AM_I = 0x%02X\n", who); //0x68 oryginał, klony zwracają też 0x70/0x72/0x98

    return zapisz_rejestr(REG_PWR_MGMT_1, 0x01)      //Wybudzenie, zegar z PLL żyroskopu X
        && zapisz_rejestr(REG_CONFIG, 0x03)          //DLPF ~44 Hz
        && zapisz_rejestr(REG_SMPLRT_DIV, 9)         //1 kHz / (1 + 9) = 100 Hz
        && zapisz_rejestr(REG_GYRO_CONFIG, 0x00)     //±250 °/s
        && zapisz_rejestr(REG_ACCEL_CONFIG, 0x00);   //±2 g
}


struct Surowe {
    int16_t ax, ay, az, temp, gx, gy, gz;
};

static bool czytaj_surowe(Surowe &s){
    uint8_t b[14];
    if (!czytaj_rejestry(REG_ACCEL_XOUT_H, b, sizeof(b))) return false;
    s.ax   = (int16_t)(b[0]  << 8 | b[1]);
    s.ay   = (int16_t)(b[2]  << 8 | b[3]);
    s.az   = (int16_t)(b[4]  << 8 | b[5]);
    s.temp = (int16_t)(b[6]  << 8 | b[7]);
    s.gx   = (int16_t)(b[8]  << 8 | b[9]);
    s.gy   = (int16_t)(b[10] << 8 | b[11]);
    s.gz   = (int16_t)(b[12] << 8 | b[13]);
    return true;
}


//Offset żyroskopu: średnia z ile_probek_kalibracji odczytów w spoczynku
static float offset_gx = 0, offset_gy = 0, offset_gz = 0;

static bool kalibracja_zyro(){
    int32_t sx = 0, sy = 0, sz = 0;
    int n = 0;
    for (int i = 0; i < ile_probek_kalibracji; i++){
        Surowe s;
        if (czytaj_surowe(s)){
            sx += s.gx;  sy += s.gy;  sz += s.gz;
            n++;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (n == 0) return false;
    offset_gx = (float)sx / n;
    offset_gy = (float)sy / n;
    offset_gz = (float)sz / n;
    Serial.printf("Kalibracja zyroskopu: offset X=%.1f Y=%.1f Z=%.1f LSB (%d probek)\n",
                  offset_gx, offset_gy, offset_gz, n);
    return true;
}


static void imu_task(void *pvParameters){
    (void)pvParameters;

    //Inicjalizacja, ponawiana co 1 s dopóki czujnik nie odpowie
    while (!mpu_init()){
        imu_ok = false;
        Serial.println("MPU6050 nie odpowiada, ponawiam za 1 s");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelay(pdMS_TO_TICKS(100)); //Czas na ustalenie się po wybudzeniu
    kalibracja_zyro();

    const float dt = okres_imu / 1000.0f;
    bool pierwszy = true;
    float roll = 0, pitch = 0;

    bool przechylona = false;
    uint32_t zmiana_od = millis();
    uint32_t ostatni_log = 0;
    int bledy = 0;

    TickType_t ostatnie_wybudzenie = xTaskGetTickCount();
    for(;;){
        vTaskDelayUntil(&ostatnie_wybudzenie, pdMS_TO_TICKS(okres_imu));

        Surowe s;
        if (!czytaj_surowe(s)){
            //Po 5 błędach z rzędu (0,5 s) czujnik uznany za niedziałający
            if (++bledy >= 5){
                imu_ok = false;
                mpu_init();
            }
            continue;
        }
        bledy = 0;
        imu_ok = true;

        DaneImu d;
        d.ax = s.ax / LSB_NA_G;
        d.ay = s.ay / LSB_NA_G;
        d.az = s.az / LSB_NA_G;
        d.gx = (s.gx - offset_gx) / LSB_NA_DPS;
        d.gy = (s.gy - offset_gy) / LSB_NA_DPS;
        d.gz = (s.gz - offset_gz) / LSB_NA_DPS;
        d.temperatura = s.temp / 340.0f + 36.53f;

        //Kąty z akcelerometru
        float roll_acc  = atan2f(d.ay, d.az) * RAD_NA_DEG;
        float pitch_acc = atan2f(-d.ax, sqrtf(d.ay * d.ay + d.az * d.az)) * RAD_NA_DEG;

        //Filtr komplementarny: żyroskop krótkoterminowo, akcelerometr usuwa dryf
        if (pierwszy){
            roll = roll_acc;
            pitch = pitch_acc;
            pierwszy = false;
        } else {
            roll  = imu_alfa * (roll  + d.gx * dt) + (1.0f - imu_alfa) * roll_acc;
            pitch = imu_alfa * (pitch + d.gy * dt) + (1.0f - imu_alfa) * pitch_acc;
        }
        d.roll = roll;
        d.pitch = pitch;

        //Kąt osi Z względem pionu z przefiltrowanych kątów
        float c = cosf(roll / RAD_NA_DEG) * cosf(pitch / RAD_NA_DEG);
        if (c > 1.0f) c = 1.0f;
        if (c < -1.0f) c = -1.0f;
        d.przechyl = acosf(c) * RAD_NA_DEG;

        if (xQueueSend(QueueImu, &d, 0) != pdTRUE){
            DaneImu odrzucona;
            xQueueReceive(QueueImu, &odrzucona, 0); //Pełna: odrzucamy najstarszą
            xQueueSend(QueueImu, &d, 0);
        }

        //Wykrywanie przewrócenia z histerezą czasową
        const uint32_t teraz = millis();
        const bool przechylona_teraz = d.przechyl > max_kat_przechylu;
        if (przechylona_teraz != przechylona){
            przechylona = przechylona_teraz;
            zmiana_od = teraz;
        }
        if (przechylona && !imu_przewrocona && teraz - zmiana_od >= czas_przechylu){
            imu_przewrocona = true;
            Serial.printf("IMU: ladowarka przewrocona (%.1f st.)\n", d.przechyl);
        }
        if (!przechylona && imu_przewrocona && teraz - zmiana_od >= czas_powrotu){
            imu_przewrocona = false;
            Serial.println("IMU: ladowarka znow stoi prosto");
        }

        //Przegrzanie z histerezą: wyłączenie powyżej max_temperatura, powrót dopiero poniżej temperatura_powrotu
        if (!imu_przegrzana && d.temperatura > max_temperatura){
            imu_przegrzana = true;
            Serial.printf("IMU: za goraco (%.1f C), ladowanie wylaczone\n", d.temperatura);
        }
        if (imu_przegrzana && d.temperatura < temperatura_powrotu){
            imu_przegrzana = false;
            Serial.printf("IMU: temperatura w normie (%.1f C)\n", d.temperatura);
        }

        if (okres_logu_imu && logi_wlaczone && teraz - ostatni_log >= okres_logu_imu){
            ostatni_log = teraz;
            Serial.printf("IMU: a=[%.2f %.2f %.2f] g  g=[%.1f %.1f %.1f] st/s  roll=%.1f pitch=%.1f przechyl=%.1f st  T=%.1f C\n",
                          d.ax, d.ay, d.az, d.gx, d.gy, d.gz, d.roll, d.pitch, d.przechyl, d.temperatura);
        }
    }
}




void imu_start(){
    Wire.begin(I2C_SDA, I2C_SCL, I2C_czestotliwosc);
    xTaskCreate(imu_task, "IMU", 4096, NULL, priorytet_imu, &imu);
}
