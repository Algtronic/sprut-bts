#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "common/events.h"
#include "machine/routine/RoutineEngine.h"

class Display;

// Таск-исполнитель: очередь routine-задачи + проводка колбэков в RoutineEngine.
//
// Вся сессия привязки — ОДИН вызов engine_->runBinding(io) в этом потоке
// (от входа до выхода). Экранные колбэки сессии тоже живут здесь
// (реализация RoutineUi поверх Display) — дирижёр экраны привязки не рисует.
//
// Диспетчер:
//   EV_START_BINDING               -> runBinding (вся сессия);
//   EV_START_SCAN / EV_START_PASSIVE_SCAN -> runScan;
//   EV_BIND_SKIP / EV_ABORT_BINDING вне сессии (просроченные) — съесть молча;
//   прочее — съесть молча (веб-сканы в привязке дропает Orchestrator, мусорные
//   типы не превращаются в скан).
//
// runOnce() публичен для нативной стендовой симуляции; в прошивке зовётся
// только из run().
class RoutineTask {
public:
    void begin(UBaseType_t queue_depth = 2);   // очередь глубина 2; стенд задаёт больше
    void start(UBaseType_t prio = 3, uint32_t stack_words = 4096);
    void post(const SystemEvent& ev);   // timeout-0

    void setEngine(RoutineEngine* e) { engine_ = e; }
    void setOrchestratorSink(bool (*sink)(const SystemEvent&));
    void setDisplay(Display* d) { display_ = d; }   // экраны привязки рисует routine

    void runOnce(const SystemEvent& ev);

private:
    static void trampoline(void* p);
    [[noreturn]] void run();
    static bool sinkTramp(const SystemEvent& ev);
    static bool pollTramp(uint32_t wait_ms, SystemEvent* out);
    bool pollImpl(uint32_t wait_ms, SystemEvent* out);
    RoutineIo makeIo();

    // RoutineUi: статические трамплины на display_ (могут быть nullptr-дисплей).
    static void uiIntroTramp();
    static void uiHeaderTramp();
    static void uiPlugTramp(int n);
    static void uiOkTramp(int n);
    static void uiReboundTramp(int from, int to);
    static void uiNvsErrorTramp(int n);
    static void uiTitleTramp();
    static void uiFullDoneTramp();
    static void uiNvsSaveErrorTramp();
    static void uiPartialDoneTramp(int bound);
    static void uiDupTramp(int n, int m);
    static void uiClearTramp();

    static RoutineTask* self_;   // один экземпляр в прошивке — проводка колбэков
    QueueHandle_t queue_ = nullptr;
    RoutineEngine* engine_ = nullptr;
    bool (*sink_)(const SystemEvent&) = nullptr;
    Display* display_ = nullptr;
};
