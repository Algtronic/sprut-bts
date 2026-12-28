#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "common/events.h"
static constexpr uint32_t kSetupWindowMs = 180000;  // первые 3 минуты: биндинг и вайп-меню
class Display;
class Results;
class Settings;

// Роутер событий (очередь/таска) с делегированием привязки.
//
// ВСЯ логика привязки живёт в RoutineEngine::runBinding (routine-поток, один
// вызов на сессию); экраны сессии рисует routine (RoutineUi). Settings нужен
// для порогов рендера скана (SCAN_COMPLETE) и меню вайпа.
// Состояния роутинга: ST_IDLE / ST_BINDING / ST_WIPE_MENU.
//
// Роутинг (лестница жестов на отпускании — см. Button.cpp):
//   EV_BTN_PRESSED: привязка -> EV_BIND_SKIP (пропуск канала, экран рисует
//     routine); меню -> вайп ТОЛЬКО датчиков + возврат в idle; idle ->
//     clearChannels + EV_START_SCAN (-1) — во время скана не гвардится,
//     второй скан ставится в очередь.
//   EV_BTN_VERY_LONG_PRESS (5-6 c) / EV_BTN_HOLD_6S (6-12 c) — вне меню это
//     одно и то же (удержание дольше 5 c): привязка -> EV_ABORT_BINDING;
//     idle в окне 180 c -> EV_START_BINDING + ST_BINDING; позже окно —
//     молча ничего. В меню различаются: HOLD_6S -> вайп ВСЕХ префов,
//     VERY_LONG -> выход из меню без вайпа.
//   EV_BTN_HOLD_12S (>12 c — открывает меню вайпа): меню — игнор; привязка —
//     EV_ABORT_BINDING + отложенное меню (wipe_menu_pending_: routine ещё
//     рисует финал сессии, меню откроется по отчёту о выходе); idle — меню
//     сразу.
//   EV_BINDING_DONE / EV_BINDING_ABORTED (отчёт routine о выходе) -> ST_IDLE;
//     если было отложенное меню — открыть его. Экраны финала уже нарисованы
//     routine. После вайпа — возврат в idle (clearChannels).
//   EV_START_SCAN / EV_START_PASSIVE_SCAN (веб): не в idle — ДРОП (скан
//     поверх привязки или меню недопустим).
//   EV_CHANNEL_CHECKING / EV_SCAN_COMPLETE: кэш обновляется, но ОТРИСОВКА
//     только в idle (застрявшие события скана не рисуют поверх плашки
//     привязки или меню вайпа). SCAN_COMPLETE — под cacheMutex.
//
// handleEvent() публичен ТОЛЬКО для нативной стендовой симуляции (test/host);
// в прошивке зовётся только из run(). postFromISR — контракт для Button.
class Orchestrator {
public:
    void begin();     // orchestratorQueue глубина 10 — ДО attachInterrupt кнопки
    void start(UBaseType_t prio = 2, uint32_t stack_words = 4096);
    void post(const SystemEvent& ev, TickType_t timeout = 0);        // timeout-0 по умолчанию
    void postFromISR(const SystemEvent& ev, BaseType_t* hpw);        // xQueueSendFromISR

    void setMeasureSink(bool (*sink)(const SystemEvent&));
    void setDisplay(Display* d) { display_ = d; }
    void setSettings(Settings* s) { settings_ = s; }   // пороги рендера скана + меню вайпа
    void setResults(Results* r) { results_ = r; }

    void handleEvent(const SystemEvent& ev);   // роутер (см. блок выше)

private:
    static void trampoline(void* p);
    [[noreturn]] void run();

    enum State { ST_IDLE, ST_BINDING, ST_WIPE_MENU };
    State state_ = ST_IDLE;
    bool wipe_menu_pending_ = false;   // HOLD_12S в привязке: меню после отчёта о выходе
    QueueHandle_t queue_ = nullptr;
    Display* display_ = nullptr;
    Settings* settings_ = nullptr;
    Results* results_ = nullptr;
    bool (*sink_)(const SystemEvent&) = nullptr;

    void openWipeMenu();        // экран меню + ST_WIPE_MENU
    void closeWipeMenu();       // clearChannels + ST_IDLE («после вайпа — idle»)
    void wipeSensorsOnly();     // короткое нажатие в меню: только датчики
    void wipeAllPrefs();        // удержание 6 c в меню: все префы
};
