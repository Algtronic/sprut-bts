#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include "common/config.h"

// Все изменяемые настройки + привязка адресов датчиков + NVS "sprut_calib".
// Владелец nvsMutex.
//
// Адреса читаются/пишутся БЕЗ лока (routine пишет, веб читает) — гонка
// сохранена. isKnown сверяет только слоты 0..count-1.
class Settings {
public:
    Settings();

    int begin();    // создание nvsMutex + загрузка из NVS; возвращает bound_cnt

    bool isKnown(DeviceAddress addr, int current_count);            // поиск адреса среди привязанных
    int fuzzySlot(const uint8_t* read, int* sunk_bits_out);         // fuzzy-сверка ROM со слотами
    void writeSlot(int n, const DeviceAddress addr);                // запись адреса в RAM-слот (memcpy)
    const uint8_t* getSlot(int n) const;                            // адрес слота n
    bool slotBound(int n) const;                                    // слот привязан (адрес не нулевой)
    int boundCount() const;                                         // число привязанных слотов

    bool clearSlot(int n);                       // очистка слота: RAM-ноль + NVS-нули с верификацией
                                                 // (перенос датчика на другой канал / чистка дублей)
    int slotOfAddress(const uint8_t* addr8) const;   // слот с этим адресом (0-based) или -1 —
                                                     // уникальность «датчик <-> канал» держит bind-логика

    // Вайп префов из меню (удержание 12 c открывает меню; короткое нажатие —
    // только датчики, удержание 6 c — всё). Возврат в idle делает Orchestrator.
    bool wipeSensors();     // все 6 слотов привязки: RAM-ноль + NVS-нули; dt/коррективы/пороги НЕ трогаются
    bool wipeAll();         // весь namespace "sprut_calib" (адреса + dt + коррективы + пороги),
                            // RAM сбрасывается к дефолтам

    bool saveSlot(int slot);            // запись адреса в NVS с контрольным чтением и memcmp
    bool saveDt();                      // запись dt в NVS
    bool saveCorrective();              // запись корректив в NVS
    bool saveThresholds();              // запись порогов в NVS

    int dt() const { return dt_; }
    void setDt(int v) { dt_ = v; }                                  // двухшаговка веба: set, затем saveDt
    float corrective(int ch) const { return r_corrective_adaptive_[ch]; }
    void setCorrective(const float* v6) {                           // копирование всех 6 каналов
        for (int i = 0; i < CHANNELS_COUNT; i++) r_corrective_adaptive_[i] = v6[i];
    }

    float thresholdService() const { return r_threshold_service_; }
    float thresholdGood() const { return r_threshold_good_; }
    float thresholdBad() const { return r_threshold_bad_; }
    void setService(float v) { r_threshold_service_ = v; }
    void setGood(float v) { r_threshold_good_ = v; }
    void setBad(float v) { r_threshold_bad_ = v; }

    bool readSlotsFromFlash(uint8_t slots[CHANNELS_COUNT][8], bool in_flash[CHANNELS_COUNT]);

private:
    // Значения по умолчанию.
    float r_corrective_adaptive_[CHANNELS_COUNT] = {0, 0, 0, 0, 0, 0};
    int dt_ = 2000;
    float r_threshold_service_ = 0.004f;
    float r_threshold_good_ = 0.010f;
    float r_threshold_bad_ = 0.025f;
    DeviceAddress temp_addresses_[CHANNELS_COUNT];
    SemaphoreHandle_t nvsMutex_ = nullptr;
    Preferences prefs_;
};
