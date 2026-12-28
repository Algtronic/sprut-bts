#include "drivers/BusOneWire.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

BusOneWire::BusOneWire(int pin) : pin_(pin), oneWire_(pin) {}

bool BusOneWire::lineHigh() {
    return (digitalRead(pin_) == HIGH);
}

// Фаза сильной подкачки конвертации температуры: ~748 мс пин жёстко держится
// в HIGH — датчики подкачиваются током напрямую, фронты линии не просядут
// (документированный режим Далласа). Если линия в idle просажена (КЗ в
// кассете) — подкачку не включаем (решение принимает convertStrong в Sensors),
// чтобы не жечь пин ESP32, просто ждём.
void BusOneWire::driveHigh748() {
    digitalWrite(pin_, HIGH);  // сначала уровень, потом драйвер — без глитча LOW
    pinMode(pin_, OUTPUT);
    vTaskDelay(pdMS_TO_TICKS(748));
    pinMode(pin_, INPUT);
}

void BusOneWire::idleWait750() {
    vTaskDelay(pdMS_TO_TICKS(750));
}
