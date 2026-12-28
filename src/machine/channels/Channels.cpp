#include "machine/channels/Channels.h"
#include <SPI.h>   // транзакции сдвигового регистра — не полагаемся на транзитивный include

Channels::Channels(BusSpi& spi) : spi_(spi) {}

void Channels::beginLatch() {
    pinMode(SR_LATCH_PIN, OUTPUT);
    digitalWrite(SR_LATCH_PIN, HIGH);
}

void Channels::beginStrip() {
    strip_.begin();
    strip_.show();
}

void Channels::beginGates() {
    for (const int i : GATE_PINS) {
        pinMode(i, OUTPUT);
        digitalWrite(i, LOW);
    }
}

// Активация реле/линии канала: пересчёт REG_DATA и вывод в сдвиговый регистр.
void Channels::connect(int ch, bool is_relay) {
    if (is_relay) {
        int cassette_idx = ch / 3;
        int local_ch = 3 + ch % 3;
        REG_DATA = (1 << ((cassette_idx * 8) + local_ch + 1));   // ch не валидируется
    } else if (ch >= 0 && ch < CHANNELS_COUNT) {
        int cassette_idx = ch / 3;
        int local_ch = ch % 3;
        REG_DATA += (1 << ((cassette_idx * 8) + local_ch + 1));
    } else REG_DATA = 0;

    // Снижена скорость + отправляем 32 бита для стабильной работы длинного каскада
    SPI.beginTransaction(SPISettings(500000, MSBFIRST, SPI_MODE0));
    digitalWrite(SR_LATCH_PIN, LOW);
    SPI.transfer(0x00);
    SPI.transfer(0x00);
    SPI.transfer(REG_DATA >> 8);
    SPI.transfer(REG_DATA & 0xFF);
    digitalWrite(SR_LATCH_PIN, HIGH);
    SPI.endTransaction();
}

void Channels::gatePinOutput(int ch) {
    pinMode(GATE_PINS[ch], OUTPUT);
}

void Channels::gateWrite(int ch, bool level) {
    digitalWrite(GATE_PINS[ch], level ? HIGH : LOW);
}

// Прижимает к земле все пины, кроме активного, чтобы библиотека NeoPixel
// не подвешивала их в INPUT и не гасила диоды.
void Channels::fixOtherPins(int active_pin) {
    for (int i = 0; i < CHANNELS_COUNT; i++) {
        if (GATE_PINS[i] != active_pin) {
            pinMode(GATE_PINS[i], OUTPUT);
            digitalWrite(GATE_PINS[i], LOW);
        }
    }
}

// LED-паттерн: setPin -> fixOtherPins -> цвет -> show.
// Цветовые триплеты передаёт RoutineEngine: (255,100,0)/(255,0,0)/(0,255,0).
void Channels::ledShow(int ch, uint8_t r, uint8_t g, uint8_t b) {
    int gate_pin = GATE_PINS[ch];
    strip_.setPin(gate_pin);
    fixOtherPins(gate_pin);
    strip_.setPixelColor(0, strip_.Color(r, g, b));
    strip_.show();
}
