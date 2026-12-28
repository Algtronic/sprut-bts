#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>

#include "common/config.h"
#include "common/events.h"
#include "common/Results.h"
#include "drivers/BusI2c.h"
#include "drivers/BusOneWire.h"
#include "drivers/BusSpi.h"
#include "machine/channels/Channels.h"
#include "machine/sensors/Sensors.h"
#include "machine/routine/RoutineEngine.h"
#include "machine/storage/Settings.h"
#include "interface/human/Display.h"
#include "interface/human/Button.h"
#include "interface/net/NetLink.h"
#include "interface/net/Http.h"
#include "orchestrator/Orchestrator.h"
#include "orchestrator/RoutineTask.h"
#include "orchestrator/NetTask.h"

// ==============================================================================
// Сборка: глобальные объекты (владельцы ресурсов) + проводка колбэками.
// Порядок объявления = порядок зависимостей конструкторов (лёгкие, без
// FreeRTOS-объектов; очереди/мьютексы создаются в begin()).
// ==============================================================================
static BusSpi busSpi;
static BusI2c busI2c;
static BusOneWire busOneWire(ONEWIRE_PIN);
static Results results;
static Settings settings;
static Channels channels(busSpi);
static Sensors sensors(busI2c, busOneWire);
static RoutineEngine engine(channels, sensors, settings, results);
static RoutineTask measureTask;
static Orchestrator orchestrator;
static Display display(busI2c);
static Button button;
static NetLink netLink;
static Http http(results, settings, sensors);
static NetTask netTask(netLink, http, display, results, settings);

// Проводка колбэков (разрывает взаимные включения заголовков).
// Orchestrator -> RoutineTask (команды, timeout-0).
static bool orchestratorToMeasure(const SystemEvent& ev) { measureTask.post(ev); return true; }
// RoutineTask/Http -> Orchestrator (отчёты и веб-команды, timeout-0).
static bool toOrchestrator(const SystemEvent& ev) { orchestrator.post(ev); return true; }
// Button ISR -> Orchestrator (xQueueSendFromISR + portYIELD_FROM_ISR — контракт Button).
static void btnToOrchestrator(const SystemEvent& ev) {
    BaseType_t hpw = pdFALSE;
    orchestrator.postFromISR(ev, &hpw);
}

void setup() {
    orchestrator.setMeasureSink(&orchestratorToMeasure);
    measureTask.setEngine(&engine);
    measureTask.setOrchestratorSink(&toOrchestrator);
    http.setOrchestratorSink(&toOrchestrator);
    // Экраны привязки рисует routine-задача (логика привязки целиком в
    // RoutineEngine::runBinding, дирижёр — только роутер кнопок).
    measureTask.setDisplay(&display);
    orchestrator.setDisplay(&display);
    orchestrator.setSettings(&settings);   // только пороги рендера скана
    orchestrator.setResults(&results);

    pinMode(SR_LATCH_PIN, OUTPUT);
    digitalWrite(SR_LATCH_PIN, HIGH);      // channels.beginLatch() ниже — через класс

    channels.beginLatch();
    netLink.beginPins();

    delay(200);
    // Отвязываем CS от аппаратного SPI
    busSpi.begin();

    orchestrator.begin();                  // orchestratorQueue = xQueueCreate(10, ...)
    measureTask.begin();                   // очередь routine-задачи = xQueueCreate(2, ...)
    results.begin();                       // cacheMutex; nvsMutex создаётся в settings.begin()
                                           // до первого использования

    channels.beginStrip();

    int bound_cnt = settings.begin();      // prefs.begin("sprut_calib", true) + загрузка

    button.begin(BTN_START_PIN, &btnToOrchestrator);   // очередь уже создана

    // MAC из eFuse чипа — уникален на устройство.
    netLink.fillMacFromEfuse();

    netLink.init();                        // Ethernet.init(W5500_CS_PIN)
    // Коннект здесь НЕ делается: цикл стоит после заставки (логотип + Bound).
    // Ретраи до lcd.init() держали экран чёрным, пока чип/PHY просыпаются.

    channels.beginGates();

    busI2c.begin();                        // Wire.begin(I2C_SDA, I2C_SCL) + setTimeOut(50)

    display.begin();                       // lcd.init/backlight/clear/createChar x4

    const char* logo = "SPRUT-BTS";
    for (int i = 0; i < 9; i++) {          // посимвольный вывод логотипа
        display.writeCharAt(3 + i, 0, logo[i]);
        delay(100);
    }

    // Сколько датчиков загружено из флеша — видно сразу при включении.
    display.showBoundCount(bound_cnt);
    delay(1500);

    // Коннект ПОСЛЕ заставки. Экран занят: логотип сверху стоит, снизу —
    // статус попытки («Net: try N/M», затем вердикт «no link» / «no DHCP»).
    // Выход либо с адресом (печатается ниже), либо по лимиту попыток: дальше
    // сеть поднимет бесконечный автоповтор в TaskWebServer (он покажет
    // «Network Restored»). 1-я попытка терпеливая (линк до 20 с — ловит
    // медленно поднимающийся PHY), остальные короткие.
    for (uint8_t attempt = 1; attempt <= NetLink::NET_START_ATTEMPTS; attempt++) {
        char msg[17];
        snprintf(msg, sizeof(msg), "Net: try %u/%u",
                 (unsigned)attempt, (unsigned)NetLink::NET_START_ATTEMPTS);
        display.printCentered(1, msg);
        uint32_t lw = (attempt == 1) ? NetLink::NET_LINK_WAIT_MS : NetLink::NET_RETRY_LINK_MS;
        if (netLink.bringUp(lw)) { netLink.setUp(true); break; }
        display.printCentered(1, netLink.linkUp() ? "Net: no DHCP" : "Net: no link");
        vTaskDelay(pdMS_TO_TICKS(NetLink::NET_START_RETRY_MS));
    }

    if (netLink.isUp()) display.writeAt(1, 1, netLink.ipString());
    else display.writeAt(1, 1, "Network Error");
    delay(2000);

    display.clearChannels();

    if (!sensors.beginAds()) {             // при ошибке загрузка продолжается
        display.showAdcError();            // шина жива, а ADS нет — видно на старте
        delay(1500);
    }

    sensors.beginDallas();

    // Прогрев шины с верификацией: до 3 попыток, пока не ответит валидно.
    for (int attempt = 0; attempt < 3; attempt++) {
        sensors.convertStrong(); // прогрев тоже с подкачкой
        float t = sensors.tempCByIndex(0);
        if (t != DEVICE_DISCONNECTED_C && t != 85.0f) break;
        sensors.beginBus();
    }
    // прочистка регистра при старте
    delay(200);
    channels.connect(-1);

    measureTask.start(3, 4096);
    orchestrator.start(2, 4096);
    netTask.start(1, 4096);
}

void loop() {
    vTaskDelay(portMAX_DELAY);
}
