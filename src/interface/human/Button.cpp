#include "interface/human/Button.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

Button* Button::self_ = nullptr;

void Button::begin(int pin, void (*emit)(const SystemEvent&)) {
    self_ = this;
    pin_ = pin;
    emit_ = emit;
    pinMode(pin_, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(pin_), isr, CHANGE);
}

// ISR кнопки: лестница удержаний на ОТПУСКАНИИ —
//   >12 c -> EV_BTN_HOLD_12S (меню вайпа префов),
//   >6 c  -> EV_BTN_HOLD_6S  (в меню — вайп всех префов; вне меню Orchestrator
//                             трактует как VERY_LONG — то же самое),
//   >5 c  -> EV_BTN_VERY_LONG_PRESS,
//   >50 мс -> EV_BTN_PRESSED, короче — дроп.
// Событие одно, по итоговой длительности: промежуточных событий во время
// удержания нет. Граница 6000 мс ровно классифицируется как VERY_LONG.
// Проводка: вместо прямого xQueueSendFromISR — emit-колбэк, реализация
// которого делает xQueueSendFromISR + portYIELD_FROM_ISR (контракт в Button.h).
void Button::isr() {
    if (!self_ || !self_->emit_) return;
    uint32_t now = xTaskGetTickCountFromISR();
    int state = digitalRead(self_->pin_);

    if (state == LOW) {
        if (!self_->btnIsPressed_) {
            self_->btnPressTime_ = now;
            self_->btnIsPressed_ = true;
        }
    } else {
        if (self_->btnIsPressed_) {
            self_->btnIsPressed_ = false;
            uint32_t duration = now - self_->btnPressTime_;
            SystemEvent ev = {};

            if (duration > pdMS_TO_TICKS(12000)) {
                ev.type = EV_BTN_HOLD_12S;
            }
            else if (duration > pdMS_TO_TICKS(6000)) {
                ev.type = EV_BTN_HOLD_6S;
            }
            else if (duration > pdMS_TO_TICKS(5000)) {
                ev.type = EV_BTN_VERY_LONG_PRESS;
            }
            else if (duration > pdMS_TO_TICKS(50)) ev.type = EV_BTN_PRESSED;
            else return;

            self_->emit_(ev);
        }
    }
}
