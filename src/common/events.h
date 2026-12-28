#pragma once
#include "common/config.h"

// Словарь событий системы.
// Поля не менять: массивы результатов едут в очередях целиком.
//
// Архитектура привязки (binding): вся сессия привязки датчиков живёт в
// RoutineEngine::runBinding (routine-поток), Orchestrator — роутер кнопок,
// отчётов и меню вайпа:
//   EV_BTN_PRESSED в привязке -> EV_BIND_SKIP в очередь routine-задачи
//                             (пропуск канала);
//   EV_BTN_VERY_LONG_PRESS (5-6 c) / EV_BTN_HOLD_6S (6-12 c) — вне меню это
//                             одно и то же: старт привязки в окне 180 c (IDLE)
//                             или EV_ABORT_BINDING (в привязке);
//   EV_BTN_HOLD_12S (>12 c)   -> меню вайпа префов; в привязке — аборт + меню
//                             после отчёта о выходе;
//   в меню: PRESSED = вайп только датчиков, HOLD_6S = вайп всех префов,
//   VERY_LONG = выход без вайпа, HOLD_12S = игнор;
//   EV_BINDING_DONE / EV_BINDING_ABORTED — отчёт routine о выходе (channel =
//   число привязанных слотов), Orchestrator снимает ST_BINDING.
//
enum EventType {
    EV_BTN_PRESSED, EV_BTN_VERY_LONG_PRESS,
    EV_BTN_HOLD_6S, EV_BTN_HOLD_12S,
    EV_START_SCAN, EV_START_PASSIVE_SCAN,
    EV_CHANNEL_CHECKING, EV_SCAN_COMPLETE,
    EV_START_BINDING, EV_TEMP_STEP_DONE,
    EV_ABORT_BINDING, EV_BINDING_ABORTED,
    EV_BIND_SKIP, EV_BINDING_DONE
};

// Компат-алиасы для эталонной стороны симуляции (reference_logic).
static const EventType EV_START_TEMP_CALIB   = EV_START_BINDING;
static const EventType EV_ABORT_TEMP_CALIB   = EV_ABORT_BINDING;
static const EventType EV_TEMP_CALIB_ABORTED = EV_BINDING_ABORTED;

struct SystemEvent {
    EventType type;
    int channel;
    float dcir_results[CHANNELS_COUNT];
    float volt_results[CHANNELS_COUNT];
    float temp_results[CHANNELS_COUNT];
};
