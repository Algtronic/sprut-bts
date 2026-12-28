#include "orchestrator/Orchestrator.h"
#include <Arduino.h>
#include <stdio.h>
#include "common/config.h"
#include "common/Results.h"
#include "common/status.h"
#include "interface/human/Display.h"
#include "machine/storage/Settings.h"

void Orchestrator::begin() {
    queue_ = xQueueCreate(10, sizeof(SystemEvent));
}

void Orchestrator::start(UBaseType_t prio, uint32_t stack_words) {
    xTaskCreate(trampoline, "Orchestrator", stack_words, this, prio, nullptr);
}

void Orchestrator::post(const SystemEvent& ev, TickType_t timeout) {
    xQueueSend(queue_, &ev, timeout);
}

void Orchestrator::postFromISR(const SystemEvent& ev, BaseType_t* hpw) {
    xQueueSendFromISR(queue_, &ev, hpw);
    if (*hpw) portYIELD_FROM_ISR();
}

void Orchestrator::setMeasureSink(bool (*sink)(const SystemEvent&)) {
    sink_ = sink;
}

void Orchestrator::trampoline(void* p) {
    static_cast<Orchestrator*>(p)->run();
}

[[noreturn]] void Orchestrator::run() {
    SystemEvent ev{};
    while (true) {
        if (xQueueReceive(queue_, &ev, portMAX_DELAY)) {
            handleEvent(ev);
        }
    }
}

// Роутер кнопок, отчётов и меню вайпа (дизайн — в Orchestrator.h).
// Логика привязки живёт в RoutineEngine::runBinding (routine-поток).
void Orchestrator::handleEvent(const SystemEvent& ev) {
    switch (ev.type) {
        case EV_BTN_VERY_LONG_PRESS:
        case EV_BTN_HOLD_6S: {
            // Удержание дольше 5 c. Вне меню VERY_LONG (5-6 c) и HOLD_6S (6-12 c)
            // означают одно и то же; в меню различаются: HOLD_6S — вайп всех
            // префов (порог 6 c — защитная секунда от случайного вайпа),
            // VERY_LONG — выход без вайпа.
            uint32_t now = xTaskGetTickCount();
            if (state_ == ST_BINDING) {
                SystemEvent cmd = {EV_ABORT_BINDING, 0};
                sink_(cmd);
            } else if (state_ == ST_WIPE_MENU) {
                if (ev.type == EV_BTN_HOLD_6S) {
                    wipeAllPrefs();
                } else {
                    closeWipeMenu();   // выход из меню без вайпа
                }
            } else if (now < pdMS_TO_TICKS(180000)) {
                // Окно старта привязки 180 c.
                state_ = ST_BINDING;
                SystemEvent cmd = {EV_START_BINDING, 0};
                sink_(cmd);   // интро/плашку рисует routine (режим знает он, не дирижёр)
            }
            // после окна — молча ничего
            break;
        }
        case EV_BTN_HOLD_12S: {
            // Удержание 12 c открывает меню вайпа; повторное удержание 12 c в
            // меню — выход без вайпа. Меню открывается ТОЛЬКО в окне 180 c —
            // тот же гейт, что у старта привязки; после окна удержание молча
            // игнорируется.
            if (state_ == ST_WIPE_MENU) {
                closeWipeMenu();
                break;
            }
            uint32_t now = xTaskGetTickCount();
            if (state_ == ST_BINDING) {
                SystemEvent cmd = {EV_ABORT_BINDING, 0};
                sink_(cmd);   // выход из привязки не гейдится — аборт работает всегда
                if (now < pdMS_TO_TICKS(180000)) {
                    wipe_menu_pending_ = true;   // routine ещё рисует финал; меню — по отчёту
                }
            } else if (now < pdMS_TO_TICKS(180000)) {
                openWipeMenu();
            }
            // после окна — молча ничего
            break;
        }
        case EV_BINDING_DONE:
        case EV_BINDING_ABORTED: {
            // Отчёт routine о выходе из сессии (channel = Bound: n/6).
            // Экраны финала (done/partial/clearChannels) уже нарисованы routine.
            state_ = ST_IDLE;
            if (wipe_menu_pending_) {
                wipe_menu_pending_ = false;
                openWipeMenu();
            }
            break;
        }
        case EV_BTN_PRESSED: {
            if (state_ == ST_BINDING) {
                // Короткое нажатие в привязке — пропуск канала.
                // Цель ведёт RoutineEngine, экран «Plug CH n» рисует routine.
                SystemEvent cmd = {EV_BIND_SKIP, 0};
                sink_(cmd);
                break;
            }
            if (state_ == ST_WIPE_MENU) {
                // Обычное нажатие в меню — вайп ТОЛЬКО привязки датчиков,
                // настройки (dt/коррективы/пороги) остаются.
                wipeSensorsOnly();
                break;
            }
            // IDLE: во время скана не гвардится — второй скан ставится в очередь.
            display_->clearChannels();
            SystemEvent cmd = {EV_START_SCAN, -1};
            sink_(cmd);
            break;
        }
        case EV_START_SCAN: {
            if (state_ != ST_IDLE) break;   // скан поверх привязки/меню запрещён
            SystemEvent cmd = {EV_START_SCAN, ev.channel};
            sink_(cmd);
            break;
        }
        case EV_START_PASSIVE_SCAN: {
            if (state_ != ST_IDLE) break;   // дроп не в idle
            SystemEvent cmd = {EV_START_PASSIVE_SCAN, -1};
            sink_(cmd);
            break;
        }
        case EV_CHANNEL_CHECKING: {
            // Кэш-отрисовка только в idle: застрявшее событие скана не должно
            // рисовать '?' поверх плашки привязки или меню вайпа.
            if (state_ == ST_IDLE) {
                display_->writeChannel(ev.channel, '?');
                display_->writeTempWarn(ev.channel, false);
            }
            break;
        }
        case EV_SCAN_COMPLETE: {   // put ПОД cacheMutex
            results_->take();
            for (int ch = 0; ch < CHANNELS_COUNT; ch++) {
                if (ev.channel == -1 || ev.channel == ch) {
                    float r = ev.dcir_results[ch];
                    float v = ev.volt_results[ch];
                    float t = ev.temp_results[ch];

                    results_->put(ch, r, v, t);

                    // Отрисовка только в idle — результат запоздалого скана
                    // не затирает плашку привязки / меню вайпа.
                    if (state_ == ST_IDLE) {
                        display_->writeChannel(ch, status::symbolFor(r,
                            settings_->thresholdService(), settings_->thresholdGood(),
                            settings_->thresholdBad()));
                        display_->writeTempWarn(ch, status::tempWarn(t));
                    }
                }
            }
            results_->setLastUpdate(millis());
            results_->give();
            break;
        }
    }
}

// --- меню вайпа префов ---

void Orchestrator::openWipeMenu() {
    state_ = ST_WIPE_MENU;
    display_->showWipeMenu();
}

void Orchestrator::closeWipeMenu() {
    // «После вайпа возврат на idle» — и после выхода без вайпа тоже.
    state_ = ST_IDLE;
    display_->clearChannels();
}

void Orchestrator::wipeSensorsOnly() {
    if (settings_->wipeSensors()) {
        display_->showSensorsWiped();
    } else {
        display_->showWipeError();
    }
    vTaskDelay(pdMS_TO_TICKS(1000));   // показать экран вайпа ~1 c (автомат
                                       // заблокирован на это время)
    closeWipeMenu();
}

void Orchestrator::wipeAllPrefs() {
    if (settings_->wipeAll()) {
        display_->showPrefsWiped();
    } else {
        display_->showWipeError();
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
    closeWipeMenu();
}


