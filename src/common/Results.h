#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdint.h>
#include "common/config.h"

// Кэш последних результатов скана.
//
// Дисциплина: все методы требуют ВНЕШНЕГО cacheMutex — отрисовка LCD под
// локом остаётся у вызывающих.
class Results {
public:
    void begin();          // создание cacheMutex
    void take();           // xSemaphoreTake(cacheMutex, portMAX_DELAY)
    void give();
    void put(int ch, float dcir, float volt, float temp);   // лок удержан вызывающим
    float dcir(int ch) const;   // лок удержан вызывающим
    float volt(int ch) const;   // лок удержан вызывающим
    float temp(int ch) const;   // лок удержан вызывающим
    uint32_t lastUpdate() const;    // лок удержан вызывающим
    void setLastUpdate(uint32_t ms);    // лок удержан вызывающим
private:
    float dcir_[CHANNELS_COUNT] = {0};
    float volt_[CHANNELS_COUNT] = {0};
    float temp_[CHANNELS_COUNT] = {0};
    uint32_t last_update_ = 0;
    SemaphoreHandle_t cacheMutex_ = nullptr;
};
