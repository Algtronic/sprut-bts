#include "interface/net/Http.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "common/config.h"

Http::Http(Results& results, Settings& settings, Sensors& sensors)
    : res_(results), st_(settings), sn_(sensors) {}

void Http::setOrchestratorSink(bool (*sink)(const SystemEvent&)) {
    sink_ = sink;
}

// Значение параметра из строки запроса:
// "GET /api/threshold?good=0.02&bad=0.03 HTTP/1.1" + "good" -> "0.02"
String Http::getQueryParam(const String& req, const char* name) {
    String needle = String(name) + "=";
    int idx = req.indexOf(needle);
    if (idx < 0) return "";
    String val = req.substring(idx + needle.length());
    int end = val.indexOf('&');
    if (end < 0) end = val.indexOf(' ');
    if (end >= 0) val = val.substring(0, end);
    return val;
}

void Http::handle(EthernetClient& client) {
    client.setTimeout(100);
    String request = client.readStringUntil('\r');
    client.flush();

    if (request.length() > 0) {
        String response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\n\r\n";
        JsonDocument doc;

        if (request.indexOf("GET /api/telemetry") >= 0) {
            res_.take();
            JsonArray channels = doc["channels"].to<JsonArray>();
            for (int i = 0; i < CHANNELS_COUNT; i++) {
                JsonObject ch = channels.add<JsonObject>();
                ch["id"] = i + 1;
                ch["v"] = res_.volt(i);
                ch["t"] = res_.temp(i);
            }
            res_.give();
            String json; serializeJson(doc, json); response += json;
        }
        else if (request.indexOf("GET /api/last_scan") >= 0) {
            res_.take();
            doc["last_scan_age_sec"] = (res_.lastUpdate() == 0) ? -1 : (millis() - res_.lastUpdate()) / 1000;
            JsonArray channels = doc["channels"].to<JsonArray>();
            for (int i = 0; i < CHANNELS_COUNT; i++) {
                JsonObject ch = channels.add<JsonObject>();
                ch["id"] = i + 1;
                ch["v"] = res_.volt(i);
                ch["dcir"] = res_.dcir(i);
                ch["t"] = res_.temp(i);
                String status = "";
                if (res_.dcir(i) == ERROR_NO_BATTERY) status = "EMPTY";
                else if (res_.dcir(i) > st_.thresholdBad()) status = "CRITICAL";
                else if (res_.dcir(i) > st_.thresholdGood()) status = "WARNING";
                else if (res_.dcir(i) > st_.thresholdService()) status = "OK";
                else status = "ERROR";
                if (res_.temp(i) == DEVICE_DISCONNECTED_C) status += " + TEMPR SENSOR ERROR";
                else if (res_.temp(i) > T_CRIT_HOT || res_.temp(i) < T_CRIT_COLD) status += " + CRITICAL TEMPR";
                else if (res_.temp(i) > T_WARN_HOT || res_.temp(i) < T_WARN_COLD) status += " + WARNING TEMPR";
                ch["status"] = status;
            }
            res_.give();
            String json; serializeJson(doc, json); response += json;
        }
        else if (request.indexOf("GET /api/discovery") >= 0) {
            JsonArray data = doc["data"].to<JsonArray>();
            for (int i = 0; i < CHANNELS_COUNT; i++) {
                JsonObject ch = data.add<JsonObject>();
                ch["{#CH_ID}"] = String(i + 1);
            }
            String json; serializeJson(doc, json); response += json;
        }
        // Диагностика NVS — читаем напрямую флеш, а не RAM (чтение — в Settings).
        else if (request.indexOf("GET /api/nvs") >= 0) {
            JsonArray arr = doc["nvs"].to<JsonArray>();
            uint8_t slots[CHANNELS_COUNT][8];
            bool in_flash[CHANNELS_COUNT];
            if (st_.readSlotsFromFlash(slots, in_flash)) {
                for (int i = 0; i < CHANNELS_COUNT; i++) {
                    uint8_t* a = slots[i];
                    bool empty = true;
                    for (int j = 0; j < 8; j++) if (a[j]) { empty = false; break; }
                    JsonObject o = arr.add<JsonObject>();
                    o["ch"] = i + 1;
                    o["in_flash"] = in_flash[i];
                    o["bound"] = !empty;
                    char hex[17] = {0};
                    for (int j = 0; j < 8; j++) sprintf(hex + j * 2, "%02X", a[j]);
                    o["addr"] = in_flash[i] ? hex : "NOT_IN_FLASH";
                }
            } else {
                doc["error"] = "nvs busy";
            }
            String json; serializeJson(doc, json); response += json;
        }
        else if (request.indexOf("GET /api/measure?ch=") >= 0) {
            int chIndex = request.indexOf("?ch=");
            int chId = request.substring(chIndex + 4).toInt() - 1;

            if (chId >= 0 && chId < CHANNELS_COUNT) {
                res_.take();
                uint32_t old_update = res_.lastUpdate();
                res_.give();

                SystemEvent ev = {EV_START_SCAN, chId};
                sink_(ev);   // timeout-0

                uint32_t start_time = millis();
                bool success = false;
                while (millis() - start_time < 2000) {   // 2000 мс < цикла канала
                    vTaskDelay(pdMS_TO_TICKS(20));

                    uint32_t current_update = 0;
                    res_.take();
                    current_update = res_.lastUpdate();
                    res_.give();

                    if (current_update != old_update) {
                        success = true;
                        break;
                    }
                }

                doc["channel"] = chId + 1;
                res_.take();
                if (success) doc["dcir"] = res_.dcir(chId);
                else doc["error"] = "timeout";
                res_.give();

                String json; serializeJson(doc, json); response += json;
            } else {
                response = "HTTP/1.1 400 Bad Request\r\n\r\nInvalid channel ID.";
            }
        }
        // dt: парсинг значения "?dt=" + сохранение во флеш.
        // Параметр в секундах, умножается на 1000.
        else if (request.indexOf("GET /api/delay?dt=") >= 0) {
            int dtIdx = request.indexOf("?dt=");
            int new_dt = request.substring(dtIdx + 4).toInt() * 1000;
            if (new_dt > 0) {
                st_.setDt(new_dt);
                doc["status"] = "accepted";
                doc["saved"] = st_.saveDt();
            } else {
                response = "HTTP/1.1 400 Bad Request\r\nContent-Type: application/json\r\nConnection: close\r\n\r\n";
                doc["error"] = "invalid dt";
            }
            doc["dt"] = st_.dt();
            String json; serializeJson(doc, json); response += json;
        }
        // Чтение текущего dt.
        else if (request.indexOf("GET /api/delay") >= 0) {
            doc["dt"] = st_.dt();
            String json; serializeJson(doc, json); response += json;
        }
        // Коррективы — единым json-пакетом, все 6 каналов одним запросом.
        // GET /api/corrective               -> {"corrective":[v,...,v]}
        // GET /api/corrective?set=v1,...,v6 -> установка + запись во флеш
        else if (request.indexOf("GET /api/corrective") >= 0) {
            int setIdx = request.indexOf("?set=");
            if (setIdx >= 0) {
                String payload = request.substring(setIdx + 5);
                int sp = payload.indexOf(' ');       // срезаем хвост " HTTP/1.1"
                if (sp >= 0) payload = payload.substring(0, sp);
                if (payload.startsWith("[")) payload = payload.substring(1);
                if (payload.endsWith("]")) payload = payload.substring(0, payload.length() - 1);

                float vals[CHANNELS_COUNT];
                int parsed = 0, pos = 0;
                while (true) {
                    int comma = payload.indexOf(',', pos);
                    String tok = (comma < 0) ? payload.substring(pos) : payload.substring(pos, comma);
                    tok.trim();
                    if (tok.length() == 0 || parsed >= CHANNELS_COUNT) { parsed = -1; break; }
                    vals[parsed++] = tok.toFloat();
                    if (comma < 0) break;
                    pos = comma + 1;
                }

                if (parsed == CHANNELS_COUNT) {
                    st_.setCorrective(vals);
                    doc["status"] = "accepted";
                    doc["saved"] = st_.saveCorrective();
                    JsonArray arr = doc["corrective"].to<JsonArray>();
                    for (int i = 0; i < CHANNELS_COUNT; i++) arr.add(st_.corrective(i));
                } else {
                    response = "HTTP/1.1 400 Bad Request\r\nContent-Type: application/json\r\nConnection: close\r\n\r\n";
                    doc["error"] = "expected 6 comma-separated floats";
                }
            } else {
                JsonArray arr = doc["corrective"].to<JsonArray>();
                for (int i = 0; i < CHANNELS_COUNT; i++) arr.add(st_.corrective(i));
            }
            String json; serializeJson(doc, json); response += json;
        }
        // Пороги — единым json-пакетом, все 3 значения одним запросом.
        // GET /api/threshold                          -> {"service":..,"good":..,"bad":..}
        // GET /api/threshold?service=..&good=..&bad=.. -> установка (можно не все) + флеш
        else if (request.indexOf("GET /api/threshold") >= 0) {
            bool has_set = false;
            String p;

            p = getQueryParam(request, "service");
            if (p.length() > 0) { st_.setService(p.toFloat()); has_set = true; }
            p = getQueryParam(request, "good");
            if (p.length() > 0) { st_.setGood(p.toFloat()); has_set = true; }
            p = getQueryParam(request, "bad");
            if (p.length() > 0) { st_.setBad(p.toFloat()); has_set = true; }

            if (has_set) {
                doc["status"] = "accepted";
                doc["saved"] = st_.saveThresholds();
            }
            doc["service"] = st_.thresholdService();
            doc["good"] = st_.thresholdGood();
            doc["bad"] = st_.thresholdBad();
            String json; serializeJson(doc, json); response += json;
        }
        else if (request.indexOf("GET /api/measure/all") >= 0) {
            SystemEvent ev = {EV_START_SCAN, -1};
            sink_(ev);
            response += "{\"status\":\"started_all\"}";
        }
        else if (request.indexOf("GET /api/measure/passive") >= 0) {
            SystemEvent ev = {EV_START_PASSIVE_SCAN, -1};
            sink_(ev);
            response += "{\"status\":\"started_passive\"}";
        }
        // Скан шины с метрикой целостности и fuzzy-сверкой со слотами.
        else if (request.indexOf("GET /api/onewire_scan") >= 0) {
            if (sn_.busy()) {   // check-then-act: между проверкой и сканом шина может заняться
                doc["error"] = "busy: scan or calibration in progress";
            } else {
                JsonArray roms = doc["found"].to<JsonArray>();

                // Метрика целостности: 10 проходов поиска, считаем долю
                // валидных ROM. 100 = линия чистая, меньше = шина сыплет битами.
                const int PASSES = 10;
                int crc_good = 0, crc_total = 0;
                DeviceAddress a;
                for (int p = 0; p < PASSES; p++) {
                    sn_.resetSearch();
                    while (sn_.search(a)) {
                        crc_total++;
                        if (Sensors::crc8(a, 7) == a[7]) crc_good++;
                    }
                }
                doc["integrity_pct"] = (crc_total > 0) ? (100 * crc_good) / crc_total : 0;
                doc["rom_reads"] = crc_total; // устройств x проходов

                // Итоговый проход: показать ROM + fuzzy-сверку с NVS.
                // slot + sunk_bits=0     -> привязанный датчик, прочитан чисто
                // slot + sunk_bits>0     -> привязанный датчик, линия провалила N бит
                // crc_ok=true без slot   -> на шине датчик, которого нет в NVS
                sn_.resetSearch();
                while (sn_.search(a)) {
                    JsonObject o = roms.add<JsonObject>();
                    char hex[17] = {0};
                    for (int j = 0; j < 8; j++) sprintf(hex + j * 2, "%02X", a[j]);
                    o["rom"] = hex;
                    o["family"] = a[0];
                    o["crc_ok"] = (Sensors::crc8(a, 7) == a[7]);

                    int sunk = -1;
                    int slot = st_.fuzzySlot(a, &sunk);
                    if (slot > 0) {
                        o["slot"] = slot;
                        o["sunk_bits"] = sunk;
                    }
                }
            }
            String json; serializeJson(doc, json); response += json;
        }
        else {
            response = "HTTP/1.1 404 Not Found\r\n\r\nEndpoint not found.";
        }
        client.print(response);
    }
}
