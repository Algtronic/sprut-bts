#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "interface/net/NetLink.h"
#include "interface/net/Http.h"
#include "interface/human/Display.h"
#include "common/Results.h"
#include "machine/storage/Settings.h"

// Веб-сервис: цикл TaskWebServer. Каркас здесь; восстановление сети —
// recoveryStep(); обработка запросов — Http::handle; client.stop() здесь.
//
// Экраны восстановления рисуются поверх активного скана.
// runOnceRecovery() публичен для нативной стендовой симуляции.
class NetTask {
public:
    NetTask(NetLink& netLink, Http& http, Display& display, Results& results, Settings& settings);

    void start(UBaseType_t prio = 1, uint32_t stack_words = 4096);

    void recoveryStep();   // шаг авто-восстановления сети (раз в 2 c)

private:
    static void trampoline(void* p);
    [[noreturn]] void run();   // основной цикл

    NetLink& netLink_;
    Http& http_;
    Display& display_;
    Results& res_;
    Settings& st_;
    uint32_t last_link_check_ = 0;
    uint32_t last_maintain_ = 0;
};
