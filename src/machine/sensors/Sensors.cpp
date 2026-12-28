#include "machine/sensors/Sensors.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

Sensors::Sensors(BusI2c& i2c, BusOneWire& ow)
    : i2c_(i2c), ow_(ow), dallas_(&ow_.raw()) {}

bool Sensors::beginAds() {
    ads_.setGain(GAIN_ONE);
    return ads_.begin();
}

void Sensors::beginDallas() {
    dallas_.begin();
    dallas_.setWaitForConversion(false);
}

void Sensors::beginBus() {
    dallas_.begin();
}

// Перечисление шины разом: используется привязкой (снимок на входе + каждый
// такт poll-цикла); beginBus() внутри — реинициализация шины.
int Sensors::enumerate(DeviceAddress out[CHANNELS_COUNT]) {
    beginBus();
    int cnt = deviceCount();
    if (cnt > CHANNELS_COUNT) cnt = CHANNELS_COUNT;
    for (int i = 0; i < cnt; i++) {
        if (!getAddress(out[i], i)) memset(out[i], 0, 8);
    }
    return cnt;
}

// Напряжение батареи: одно плечо (SE CH0), без инверсии знака.
float Sensors::readBusVoltage() {
    float voltage = 0.0f;   // 0.0 при ЛЮБОЙ неудаче — дальше сработает предохранитель

    if (i2c_.take(250)) {   // таймаут 250 мс: при занятой шине вернётся 0 (сработает предохранитель)
        if (i2c_.adsAlive()) {
            const int16_t adc_val = ads_.readADC_SingleEnded(0);
            voltage = ads_.computeVolts(adc_val) * VOLTAGE_DIVIDER_COEFF;
        } else {
            i2c_.recoverBus();   // попытка оживить; чтение всё равно вернёт 0 -> EMPTY
        }
        i2c_.give();
    }
    return voltage;
}

// Конвертация температуры с сильной подкачкой: запрос конвертации, затем при
// высоком уровне в idle — 748 мс жёсткого HIGH (датчики подкачиваются током
// напрямую, фронты линии не просядут; документированный режим Далласа).
// Если линия в idle просажена (КЗ в кассете) — подкачка не включается,
// чтобы не жечь пин ESP32, просто ждём 750 мс.
void Sensors::convertStrong() {
    dallas_.requestTemperatures();
    vTaskDelay(pdMS_TO_TICKS(2));
    if (ow_.lineHigh()) {
        ow_.driveHigh748();
    } else {
        vTaskDelay(pdMS_TO_TICKS(750));
    }
}

float Sensors::tempC(const uint8_t* addr8) {
    return dallas_.getTempC(addr8);
}

float Sensors::tempCByIndex(int i) {
    return dallas_.getTempCByIndex(i);
}

bool Sensors::getAddress(uint8_t* addr8, int idx) {
    return dallas_.getAddress(addr8, idx);
}

void Sensors::resetSearch() {
    ow_.raw().reset_search();
}

bool Sensors::search(uint8_t* addr8) {
    return ow_.raw().search(addr8);
}
