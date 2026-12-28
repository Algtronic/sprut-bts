#pragma once
#include <OneWire.h>
#include "common/config.h"

// 1-Wire шина (пин ONEWIRE_PIN): примитивы сильной подкачки.
// Тайминги 2/748/750 мс не менять.
// DallasTemperature и Http-скан получают шину через raw() в обход класса.
class BusOneWire {
public:
    explicit BusOneWire(int pin);
    OneWire& raw() { return oneWire_; }
    bool lineHigh();        // digitalRead(pin) == HIGH
    void driveHigh748();    // подкачка: сначала уровень, потом драйвер — без глитча LOW
    void idleWait750();     // линия просажена (КЗ) — просто ждём 750 мс
private:
    int pin_;
    OneWire oneWire_;
};
