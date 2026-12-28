#pragma once
#include <Arduino.h>
#include "common/events.h"

// Жесты кнопки: ISR + классификация. На отпускании — PRESSED (50 мс..5 c),
// VERY_LONG (5-6 c), HOLD_6S (6-12 c), HOLD_12S (>12 c).
// Политик не знает: жест уходит наружу через emit-колбэк.
// КОНТРАКТ emit: вызывается из ISR; реализация обязана быть ISR-безопасной
// (Orchestrator::postFromISR: xQueueSendFromISR + portYIELD_FROM_ISR).
class Button {
public:
    void begin(int pin, void (*emit)(const SystemEvent&));   // INPUT_PULLUP + attachInterrupt

private:
    static void IRAM_ATTR isr();   // классификация жеста по длительности удержания
    static Button* self_;
    volatile uint32_t btnPressTime_ = 0;
    volatile bool btnIsPressed_ = false;
    int pin_ = 0;
    void (*emit_)(const SystemEvent&) = nullptr;
};
