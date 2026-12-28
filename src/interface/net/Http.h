#pragma once
#include <Ethernet.h>
#include <ArduinoJson.h>
#include "common/events.h"
#include "common/Results.h"
#include "machine/sensors/Sensors.h"
#include "machine/storage/Settings.h"

// Парсинг запросов и JSON-ответы: весь HTTP-диспетчер. Тело чтения слотов
// для /api/nvs живёт в Settings::readSlotsFromFlash, JSON строится здесь.
// client.stop() остаётся у NetTask.
//
// Сохранённые дисциплины: timeout-0 отправки событий, check-then-act busy,
// таймаут /api/measure?ch 2000 мс < цикла канала.
class Http {
public:
    Http(Results& results, Settings& settings, Sensors& sensors);
    void setOrchestratorSink(bool (*sink)(const SystemEvent&));

    void handle(EthernetClient& client);   // разбор запроса и ответ

private:
    static String getQueryParam(const String& req, const char* name);   // значение параметра из строки запроса

    Results& res_;
    Settings& st_;
    Sensors& sn_;
    bool (*sink_)(const SystemEvent&) = nullptr;
};
