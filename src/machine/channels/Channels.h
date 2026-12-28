#pragma once
#include <Adafruit_NeoPixel.h>
#include "common/config.h"
#include "drivers/BusSpi.h"

// Сдвиговый регистр (релейные+измерительные линии), затворы-мосфеты, WS2812.
// Единственный владелец REG_DATA и SR_LATCH.
//
// relay-ветка connect() не валидирует ch — сдвиг >=16 при ch>=6.
// «+=» безопасен ТОЛЬКО дисциплиной connect(-1) между каналами.
class Channels {
public:
    explicit Channels(BusSpi& spi);
    void beginLatch();   // pinMode(SR_LATCH_PIN, OUTPUT) + HIGH
    void beginStrip();   // strip.begin() + show()
    void beginGates();   // все GATE_PINS: OUTPUT + LOW

    void connect(int ch, bool is_relay = false);  // вывод байта REG_DATA в сдвиговый регистр
    void gatePinOutput(int ch);                   // pinMode(gate, OUTPUT)
    void gateWrite(int ch, bool level);           // digitalWrite(gate, HIGH/LOW)
    void fixOtherPins(int active_pin);            // прижим всех неактивных гейтов к земле
    void ledShow(int ch, uint8_t r, uint8_t g, uint8_t b);  // setPin+fixOtherPins+color+show

private:
    BusSpi& spi_;
    uint16_t REG_DATA = 0;   // текущее состояние выходов регистра
    Adafruit_NeoPixel strip_{1, 0, NEO_GRB + NEO_KHZ800};   // один пиксель на канал
};
