#pragma once
#include <LiquidCrystal_I2C.h>
#include <Arduino.h>
#include "drivers/BusI2c.h"

// Вывод на LCD 16x2 (I2C 0x27). Политик нет: пороги сюда не заходят
// (маппинг результата в символ — common/status.h, его делает вызывающий).
//
// Два уровня API: БАЗОВЫЕ примитивы (writeAt/writeCharAt/printCentered/
// rawClear) и СЕМАНТИЧЕСКИЕ методы (writeChannel/writeTempWarn/showBindIntro/...),
// каждый из которых знает, что именно изображает экран. Автомата внутри нет.
// Каждый метод сам берёт i2cMutex (portMAX_DELAY).
class Display {
public:
    explicit Display(BusI2c& i2c);

    // --- базовые примитивы ---
    void begin();                                // init+backlight+clear+createChar x4
    void rawClear();                             // lcd.clear() под локом
    void writeCharAt(int col, int row, char c);  // посимвольный логотип
    void writeAt(int col, int row, const char* text);   // сырой вывод
    void writeAt(int col, int row, const String& text); // сырой вывод (IP-экран)
    void printCentered(int row, const char* text);      // центрированный вывод в строке

    // --- семантика: что именно изображено ---
    void clearChannels();                        // «1 2 3 4 5 6» после clear
    void writeChannel(int idx, uint8_t sym);     // символ сопротивления в колонку канала
    void writeTempWarn(int idx, bool warn);      // значок перегрева/переохлаждения

    // Экраны привязки (binding). Вход в сессию ВСЕГДА начинается с чистого
    // экрана + плашки «SENSOR BINDING» сверху — смешанный вид «номера каналов
    // + Plug CH 1» исключён при любом входе.
    void showBindIntro();                        // clear + плашка + «Disconnect ALL!» (свежий режим)
    void showBindHeader();                       // clear + плашка (вход в режиме с привязанными)
    void showBindTitle();                        // плашка в строке 0 без clear — восстановление после ошибки NVS
    void showPlugChannel(int n);                 // «Plug CH n»
    void showChannelOk(int n);                   // «CHn OK!»
    void showNvsError(int n);                    // «NVS ERR CHn»
    // Перенос датчика с канала на канал; текст в 16 колонок — «Rebind CHn->CHm»
    // (ASCII-стрелка, без собственного символа LCD). Вызывает routine-задача.
    void showRebound(int from, int to);          // «Rebind CHn->CHm» в строке 1
    void showDupChans(int n, int m);             // «DUP CHn=CHm» в строке 0 — чистка legacy-дублей
    void showFullBindDone();                     // «Full bind done» + «Saving NVS...»
    void showNvsSaveError();                     // «NVS Save Error!»
    void showPartialBindDone(int bound);         // «Partial bind ok» + «Bound: b/6»
                                                 // (частичный выход из сессии)
    // --- меню вайпа префов: рисует Orchestrator (idle-контекст) ---
    void showWipeMenu();                         // clear + «Wipe preferences» + подсказка
    void showSensorsWiped();                     // clear + «Sensors wiped»
    void showPrefsWiped();                       // clear + «Prefs wiped»
    void showWipeError();                        // clear + «Wipe failed»
    void showBoundCount(int bound);              // «Bound: b/6»
    void showAdcError();                         // «ADC ERROR 0x48»
    void showNetRestored(const String& ip);      // «Network Restored» + IP

private:
    BusI2c& i2c_;
    LiquidCrystal_I2C lcd_{0x27, 16, 2};   // адрес I2C 0x27
};
