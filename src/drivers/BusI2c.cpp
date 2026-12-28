#include "drivers/BusI2c.h"
#include <Wire.h>
#include "common/config.h"

void BusI2c::begin() {
    i2cMutex_ = xSemaphoreCreateMutex();
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    Wire.setTimeOut(50);    // мс: потолок ОДНОЙ транзакции (проба/чтение/LCD) на мёртвой шине
}

bool BusI2c::take(uint32_t wait_ms) {
    return (xSemaphoreTake(i2cMutex_, pdMS_TO_TICKS(wait_ms)) == pdTRUE);
}

bool BusI2c::takeForever() {
    return (xSemaphoreTake(i2cMutex_, portMAX_DELAY) == pdTRUE);
}

void BusI2c::give() {
    xSemaphoreGive(i2cMutex_);
}

// Проба «жив ли ADS1115 на шине» — ждём ACK на адрес 0x48 (~1 мс).
// Адрес литералом: драйвер шины не включает заголовок ADS-библиотеки,
// значение совпадает с ADS1X15_ADDRESS.
bool BusI2c::adsAlive() {
    Wire.beginTransmission(0x48);              // ADS1X15_ADDRESS = 0x48
    return (Wire.endTransmission() == 0);      // 0 = ACK
}

// Высвобождение зависшей шины: раб (ADS или LCD-плата) может зажать SDA в
// LOW посреди транзакции. 9 тактов SCL заставляют его дотактировать бит
// и отпустить линию, затем STOP-условие.
bool BusI2c::recoverBus() {
    Wire.end();                                 // отцепляем аппаратный I2C от пинов

    pinMode(I2C_SCL_PIN, OUTPUT_OPEN_DRAIN);    // дальше руками, открытым стоком
    pinMode(I2C_SDA_PIN, INPUT_PULLUP);         // внешняя подтяжка на шине уже есть, линию читаем

    int clocks = 0;                             // пока SDA прижата — качаем SCL
    while ((digitalRead(I2C_SDA_PIN) == LOW) && (clocks < 9)) {
        digitalWrite(I2C_SCL_PIN, LOW);   delayMicroseconds(5);
        digitalWrite(I2C_SCL_PIN, HIGH);  delayMicroseconds(5);
        clocks++;
    }

    pinMode(I2C_SDA_PIN, OUTPUT_OPEN_DRAIN);    // STOP-условие: SDA 1->0->1 при SCL HIGH
    digitalWrite(I2C_SDA_PIN, LOW);   delayMicroseconds(5);
    digitalWrite(I2C_SDA_PIN, HIGH);  delayMicroseconds(5);

    bool released = (digitalRead(I2C_SDA_PIN) == HIGH);
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);       // возвращаем пины драйверу
    return released;                            // false = жёсткое КЗ, шина мертва до вскрытия
}
