#pragma once
#include <Adafruit_ADS1X15.h>
#include <DallasTemperature.h>
#include "common/config.h"
#include "drivers/BusI2c.h"
#include "drivers/BusOneWire.h"

// ADS1115 (напряжение) + Dallas/OneWire (температуры) + busy-флаг шины.
//
// busy — volatile без атомарности: check-then-act гонка с вебом сохранена.
class Sensors {
public:
    Sensors(BusI2c& i2c, BusOneWire& ow);

    bool beginAds();       // ads.setGain(GAIN_ONE) + ads.begin()
    void beginDallas();    // sensors.begin() + setWaitForConversion(false)
    void beginBus();       // sensors.begin() — реинициализация шины (циклы привязки/скана)

    float readBusVoltage();    // напряжение батареи: single-ended CH0, без инверсии знака
    void convertStrong();      // конвертация температуры с сильной подкачкой

    float tempC(const uint8_t* addr8);    // sensors.getTempC
    float tempCByIndex(int i);            // sensors.getTempCByIndex
    int deviceCount() { return dallas_.getDeviceCount(); }
    bool getAddress(uint8_t* addr8, int idx);

    // Перечисление шины разом — beginBus + deviceCount + getAddress.
    // Привязка зовёт его на входе (снимок шины) и в каждом такте poll-цикла
    // (begin() каждые 500 мс). Возвращает число адресов (<= 6); при сбое
    // getAddress слот обнуляется — нулевой адрес никогда не совпадёт
    // ни с одним привязанным.
    int enumerate(DeviceAddress out[CHANNELS_COUNT]);

    bool busy() const { return onewire_busy_; }
    void setBusy(bool b) { onewire_busy_ = b; }

    void resetSearch();                    // oneWire.reset_search
    bool search(uint8_t* addr8);           // oneWire.search
    static uint8_t crc8(const uint8_t* addr, uint8_t len) { return OneWire::crc8(addr, len); }

private:
    BusI2c& i2c_;
    BusOneWire& ow_;
    Adafruit_ADS1115 ads_;
    DallasTemperature dallas_;
    volatile bool onewire_busy_ = false;   // шина занята сканом или привязкой
};
