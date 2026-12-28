#include "common/Results.h"

void Results::begin() {
    cacheMutex_ = xSemaphoreCreateMutex();
}

void Results::take() {
    xSemaphoreTake(cacheMutex_, portMAX_DELAY);
}

void Results::give() {
    xSemaphoreGive(cacheMutex_);
}

void Results::put(int ch, float dcir, float volt, float temp) {
    dcir_[ch] = dcir;
    volt_[ch] = volt;
    temp_[ch] = temp;
}

float Results::dcir(int ch) const { return dcir_[ch]; }
float Results::volt(int ch) const { return volt_[ch]; }
float Results::temp(int ch) const { return temp_[ch]; }

uint32_t Results::lastUpdate() const { return last_update_; }
void Results::setLastUpdate(uint32_t ms) { last_update_ = ms; }
