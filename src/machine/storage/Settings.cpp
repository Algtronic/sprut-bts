#include "machine/storage/Settings.h"
#include <string.h>
#include <Arduino.h>

Settings::Settings() {
    memset(temp_addresses_, 0, sizeof(temp_addresses_));
}

// Загрузка привязки и настроек из NVS. Возвращает количество привязанных
// слотов (для boot-экрана «Bound: N/6»).
int Settings::begin() {
    nvsMutex_ = xSemaphoreCreateMutex();

    prefs_.begin("sprut_calib", true);

    // Подгружаем адреса датчиков, чистим пустые слоты, считаем привязанные
    int bound_cnt = 0;
    for (int i = 0; i < CHANNELS_COUNT; i++) {
        String key = "t_addr" + String(i);
        size_t len = prefs_.getBytesLength(key.c_str());
        if (len == 8) {
            prefs_.getBytes(key.c_str(), temp_addresses_[i], 8);
        } else {
            memset(temp_addresses_[i], 0, 8);
        }
        bool empty = true;
        for (int j = 0; j < 8; j++) if (temp_addresses_[i][j]) { empty = false; break; }
        if (empty) {
            memset(temp_addresses_[i], 0, 8);
        } else {
            bound_cnt++;
        }
    }
    // Подгружаем настройки измерения из флеша.
    // Если ключей ещё нет (первый запуск) — остаются дефолты из кода.
    int dt_flash = prefs_.getInt("dt", dt_);
    if (dt_flash > 0) dt_ = dt_flash;
    if (prefs_.getBytesLength("r_corr") == sizeof(r_corrective_adaptive_)) {
        prefs_.getBytes("r_corr", r_corrective_adaptive_, sizeof(r_corrective_adaptive_));
    }
    r_threshold_service_ = prefs_.getFloat("thr_svc", r_threshold_service_);
    r_threshold_good_    = prefs_.getFloat("thr_good", r_threshold_good_);
    r_threshold_bad_     = prefs_.getFloat("thr_bad", r_threshold_bad_);
    prefs_.end();
    return bound_cnt;
}

// Поиск адреса среди привязанных слотов 0..current_count-1.
bool Settings::isKnown(DeviceAddress addr, int current_count) {
    for (int i = 0; i < current_count; i++) {
        bool match = true;
        for (int j = 0; j < 8; j++) {
            if (temp_addresses_[i][j] != addr[j]) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

// Fuzzy-сверка прочитанного ROM с привязанными адресами. Провалы на шине
// идут всегда 1->0 (единицы проваливаются в нули): если в прочитанном есть
// единицы там, где в эталоне нули — это ЧУЖОЙ ROM; если отличия только в
// провалившихся битах — это НАШ датчик, прочитан криво.
// Возвращает номер слота (1-based) или 0; sunk_bits_out — сколько бит провалилось.
int Settings::fuzzySlot(const uint8_t* read, int* sunk_bits_out) {
    for (int s = 0; s < CHANNELS_COUNT; s++) {
        bool bound = false;
        for (int j = 0; j < 8; j++) if (temp_addresses_[s][j]) { bound = true; break; }
        if (!bound) continue;

        int diff = 0;
        bool foreign = false;
        for (int j = 0; j < 8; j++) {
            if (read[j] & ~temp_addresses_[s][j]) { foreign = true; break; }
            uint8_t sunk = temp_addresses_[s][j] & ~read[j];
            while (sunk) { diff += (sunk & 1); sunk >>= 1; }
        }
        if (!foreign && diff <= 24) {
            if (sunk_bits_out) *sunk_bits_out = diff;
            return s + 1;
        }
    }
    if (sunk_bits_out) *sunk_bits_out = -1;
    return 0;
}

void Settings::writeSlot(int n, const DeviceAddress addr) {
    memcpy(temp_addresses_[n], addr, 8);
}

const uint8_t* Settings::getSlot(int n) const {
    return temp_addresses_[n];
}

// Слот привязан, если адрес не нулевой.
bool Settings::slotBound(int n) const {
    bool slot_bound = false;
    for (int j = 0; j < 8; j++) if (temp_addresses_[n][j]) { slot_bound = true; break; }
    return slot_bound;
}

// Число привязанных слотов.
int Settings::boundCount() const {
    int bound = 0;
    for (int i = 0; i < CHANNELS_COUNT; i++) {
        for (int j = 0; j < 8; j++) {
            if (temp_addresses_[i][j]) { bound++; break; }
        }
    }
    return bound;
}

// Запись адреса слота в NVS с контрольным чтением и memcmp.
bool Settings::saveSlot(int slot) {
    if (slot < 0 || slot >= CHANNELS_COUNT) return false;

    bool empty = true;
    for (int j = 0; j < 8; j++) if (temp_addresses_[slot][j]) { empty = false; break; }
    if (empty) return false;

    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        String key = "t_addr" + String(slot);
        prefs_.begin("sprut_calib", false);
        size_t written = prefs_.putBytes(key.c_str(), temp_addresses_[slot], 8);
        uint8_t verify[8] = {0};
        size_t rlen = prefs_.getBytes(key.c_str(), verify, 8);
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
        ok = (written == 8 && rlen == 8 && memcmp(verify, temp_addresses_[slot], 8) == 0);
    }
    return ok;
}

// Очистка слота — RAM-ноль + нули в NVS (ключ остаётся, читается как пустой:
// Settings::begin() считает все-нулевой слот несвязанным; /api/nvs показывает
// пустой слот). Без remove(): тот же шаблон «запись + контрольное чтение»,
// что и в saveSlot. Владелец nvsMutex.
bool Settings::clearSlot(int n) {
    if (n < 0 || n >= CHANNELS_COUNT) return false;

    memset(temp_addresses_[n], 0, 8);

    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        String key = "t_addr" + String(n);
        uint8_t zeros[8] = {0};
        uint8_t verify[8] = {0};
        prefs_.begin("sprut_calib", false);
        size_t written = prefs_.putBytes(key.c_str(), zeros, 8);
        size_t rlen = prefs_.getBytes(key.c_str(), verify, 8);
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
        ok = (written == 8 && rlen == 8 && memcmp(verify, zeros, 8) == 0);
    }
    return ok;
}

// Слот, в котором сидит этот адрес (0-based), или -1.
// Пустые слоты пропускаются; уникальность «датчик <-> канал» обеспечивается
// bind-логикой (перенос чистит источник, вытеснение чистит цель).
int Settings::slotOfAddress(const uint8_t* addr8) const {
    for (int i = 0; i < CHANNELS_COUNT; i++) {
        if (!slotBound(i)) continue;
        if (memcmp(temp_addresses_[i], addr8, 8) == 0) return i;
    }
    return -1;
}

// Вайп ТОЛЬКО привязки датчиков (короткое нажатие в меню).
// Каждый слот — через clearSlot (RAM-ноль + NVS-нули с верификацией);
// dt/коррективы/пороги не трогаются.
bool Settings::wipeSensors() {
    bool ok = true;
    for (int i = 0; i < CHANNELS_COUNT; i++) {
        if (!clearSlot(i)) ok = false;
    }
    return ok;
}

// Вайп ВСЕХ префов (удержание 6 c в меню): namespace "sprut_calib" целиком
// (Preferences::clear) + RAM к дефолтам.
bool Settings::wipeAll() {
    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        prefs_.begin("sprut_calib", false);
        ok = prefs_.clear();
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
    }
    memset(temp_addresses_, 0, sizeof(temp_addresses_));
    for (int i = 0; i < CHANNELS_COUNT; i++) r_corrective_adaptive_[i] = 0;
    dt_ = 2000;
    r_threshold_service_ = 0.004f;
    r_threshold_good_ = 0.010f;
    r_threshold_bad_ = 0.025f;
    return ok;
}

// Сохранение настроек измерения во флеш. Всё лежит в том же namespace
// "sprut_calib", что и адреса датчиков.
// Ключи: "dt" (int), "r_corr" (блоб из 6 float), "thr_svc"/"thr_good"/"thr_bad" (float).
bool Settings::saveDt() {
    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        prefs_.begin("sprut_calib", false);
        ok = (prefs_.putInt("dt", dt_) == 4);
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
    }
    return ok;
}

// Запись блоба корректив (6 float) в NVS.
bool Settings::saveCorrective() {
    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        prefs_.begin("sprut_calib", false);
        ok = (prefs_.putBytes("r_corr", r_corrective_adaptive_, sizeof(r_corrective_adaptive_))
              == sizeof(r_corrective_adaptive_));
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
    }
    return ok;
}

// Запись трёх порогов в NVS.
bool Settings::saveThresholds() {
    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        prefs_.begin("sprut_calib", false);
        ok = (prefs_.putFloat("thr_svc", r_threshold_service_) == 4)
          && (prefs_.putFloat("thr_good", r_threshold_good_) == 4)
          && (prefs_.putFloat("thr_bad", r_threshold_bad_) == 4);
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
    }
    return ok;
}

// Диагностика NVS — читаем напрямую флеш, а не RAM; один лок и один begin/end.
bool Settings::readSlotsFromFlash(uint8_t slots[CHANNELS_COUNT][8], bool in_flash[CHANNELS_COUNT]) {
    bool ok = false;
    if (xSemaphoreTake(nvsMutex_, pdMS_TO_TICKS(3000)) == pdTRUE) {
        prefs_.begin("sprut_calib", true);
        for (int i = 0; i < CHANNELS_COUNT; i++) {
            String key = "t_addr" + String(i);
            uint8_t a[8] = {0};
            size_t len = prefs_.getBytesLength(key.c_str());
            in_flash[i] = (len == 8);
            if (in_flash[i]) prefs_.getBytes(key.c_str(), a, 8);
            memcpy(slots[i], a, 8);
        }
        prefs_.end();
        xSemaphoreGive(nvsMutex_);
        ok = true;
    }
    return ok;
}
