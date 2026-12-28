#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdint.h>

// Шина I2C: владелец i2cMutex + восстановление зависшей шины.
// Потребители: Display (все операции LCD), Sensors (ADS).
class BusI2c {
public:
    void begin();          // мьютекс + Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN) + setTimeOut(50)
    bool take(uint32_t wait_ms);   // xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(wait_ms))
    bool takeForever();            // xSemaphoreTake(i2cMutex, portMAX_DELAY)
    void give();
    bool adsAlive();       // проба «жив ли ADS1115» — ждёт ACK на адрес 0x48
    bool recoverBus();     // высвобождение зависшей шины
private:
    SemaphoreHandle_t i2cMutex_ = nullptr;
};
