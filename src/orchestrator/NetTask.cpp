#include "orchestrator/NetTask.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "common/status.h"

NetTask::NetTask(NetLink& netLink, Http& http, Display& display, Results& results, Settings& settings)
    : netLink_(netLink), http_(http), display_(display), res_(results), st_(settings) {}

void NetTask::start(UBaseType_t prio, uint32_t stack_words) {
    xTaskCreate(trampoline, "WebTask", stack_words, this, prio, nullptr);
}

void NetTask::trampoline(void* p) {
    static_cast<NetTask*>(p)->run();
}

[[noreturn]] void NetTask::run() {
    while (true) {
        recoveryStep();

        // === 2. ОБРАБОТКА ВЕБ-ЗАПРОСОВ ===
        EthernetClient client = netLink_.accept();
        if (client) {
            http_.handle(client);
            client.stop();
        }
        // Отдаем процессорное время системе на 10 мс.
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// === 1. АВТО-ВОССТАНОВЛЕНИЕ СЕТИ ===
void NetTask::recoveryStep() {
    if (millis() - last_link_check_ > 2000) {
        last_link_check_ = millis();

        // Продление DHCP-lease: без maintain() lease истекает через часы,
        // link остаётся UP, старый IP висит в чипе — веб умирает молча, а
        // авто-восстановление не срабатывает (по его логике всё «живо»).
        // При RENEW/REBIND_OK библиотека сама перезапишет IP в чипе.
        if (netLink_.isUp() && millis() - last_maintain_ > 10000) {
            last_maintain_ = millis();
            netLink_.maintain();
        }

        if (netLink_.isDead()) {
            netLink_.setUp(false);
            if (netLink_.bringUp(5000)) { // в задаче линк ждём короче: 5 с
                netLink_.setUp(true);

                display_.showNetRestored(netLink_.ipString());
                vTaskDelay(pdMS_TO_TICKS(2500));   // поверх активного скана

                display_.clearChannels();

                res_.take();
                for (int ch = 0; ch < CHANNELS_COUNT; ch++) {
                    float r = res_.dcir(ch);
                    float t = res_.temp(ch);
                    display_.writeChannel(ch, status::symbolFor(r,
                        st_.thresholdService(), st_.thresholdGood(), st_.thresholdBad()));
                    display_.writeTempWarn(ch, status::tempWarn(t));
                }
                res_.give();
            }
        }
    }
}
