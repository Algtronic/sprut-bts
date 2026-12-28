#include "interface/human/Display.h"
#include <string.h>
#include <stdio.h>

Display::Display(BusI2c& i2c) : i2c_(i2c) {}

// Без лока: однопоточно на буте, до старта задач.
void Display::begin() {
    lcd_.init();
    lcd_.backlight();
    lcd_.clear();
    static byte iconCheck[8] = {
        0b01110, 0b11111, 0b11111, 0b11111,
        0b11111, 0b11111, 0b11111, 0b11111
    };
    static byte iconWarn[8]  = {
        0b01110, 0b10001, 0b10001, 0b10001,
        0b11111, 0b11111, 0b11111, 0b11111
    };
    static byte iconFail[8]  = {
        0b01110, 0b10001, 0b11011, 0b10101,
        0b11011, 0b10001, 0b10001, 0b11111
    };
    static byte iconTempFail[8]  = {
        0b00001, 0b00001, 0b00001, 0b01000,
        0b01001, 0b11100, 0b01000, 0b01110
    };
    lcd_.createChar(0, iconCheck);
    lcd_.createChar(1, iconWarn);
    lcd_.createChar(2, iconFail);
    lcd_.createChar(3, iconTempFail);
}

void Display::rawClear() {
    if (i2c_.takeForever()) {
        lcd_.clear();
        i2c_.give();
    }
}

void Display::writeCharAt(int col, int row, char c) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(col, row);
        lcd_.print(c);
        i2c_.give();
    }
}

void Display::writeAt(int col, int row, const char* text) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(col, row);
        lcd_.print(text);
        i2c_.give();
    }
}

void Display::writeAt(int col, int row, const String& text) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(col, row);
        lcd_.print(text);
        i2c_.give();
    }
}

// Центрирование по 16 колонкам: пробелы слева = (16 - длина)/2.
void Display::printCentered(int row, const char* text) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(0, row);
        lcd_.print("                ");
        int spaces = (16 - strlen(text)) / 2;
        lcd_.setCursor(spaces > 0 ? spaces : 0, row);
        lcd_.print(text);
        i2c_.give();
    }
}

// Очистка и шапка «1 2 3 4 5 6»; лок внутри метода.
void Display::clearChannels() {
    if (i2c_.takeForever()) {
        lcd_.clear();
        lcd_.setCursor(0, 0);
        lcd_.print("1 2 3 4 5 6");
        i2c_.give();
    }
}

// Символ сопротивления в колонку канала (позиция idx*2, строка 1).
void Display::writeChannel(int idx, uint8_t sym) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(idx * 2, 1);
        lcd_.write(sym);
        i2c_.give();
    }
}

// Значок перегрева/переохлаждения (позиция idx*2+1, строка 0) или пробел.
void Display::writeTempWarn(int idx, bool warn) {
    if (i2c_.takeForever()) {
        lcd_.setCursor(idx * 2 + 1, 0);
        if (warn) {
            lcd_.write(3);
        } else {
            lcd_.print(' ');
        }
        i2c_.give();
    }
}

// Плашка привязки — единое слово на всех экранах сессии.
static const char* BIND_HEADER = "SENSOR BINDING";

void Display::showBindIntro() {   // интро свежего режима: clear + плашка + «Disconnect ALL!»
    rawClear();
    printCentered(0, BIND_HEADER);
    printCentered(1, "Disconnect ALL!");
}

void Display::showBindHeader() {   // вход в сессию при уже привязанных датчиках
    rawClear();
    printCentered(0, BIND_HEADER);
}

void Display::showBindTitle() {   // восстановление плашки без clear (после NVS ERR)
    printCentered(0, BIND_HEADER);
}

void Display::showPlugChannel(int n) {
    char msg[16];
    sprintf(msg, "Plug CH %d", n);
    printCentered(1, msg);
}

void Display::showChannelOk(int n) {
    char msg[16];
    sprintf(msg, "CH%d OK!", n);
    printCentered(1, msg);
}

void Display::showNvsError(int n) {
    char err[17];
    sprintf(err, "NVS ERR CH%d", n);
    printCentered(0, err);
}

// Сообщение о переносе датчика: «CHn rebound to CHm» (18 символов) в 16
// колонок не влезает — вариант «Rebind CHn->CHm» (ASCII-стрелка).
void Display::showRebound(int from, int to) {
    char msg[17];
    sprintf(msg, "Rebind CH%d->CH%d", from, to);
    printCentered(1, msg);
}

// Сообщение о чистке legacy-дублей адресов в слотах: «DUP CHn=CHm» в строке 0.
void Display::showDupChans(int n, int m) {
    char err[17];
    sprintf(err, "DUP CH%d=CH%d", n, m);
    printCentered(0, err);
}

void Display::showFullBindDone() {
    printCentered(0, "Full bind done");
    printCentered(1, "Saving NVS...");
}

void Display::showNvsSaveError() {
    printCentered(1, "NVS Save Error!");
}

void Display::showPartialBindDone(int bound) {
    printCentered(0, "Partial bind ok");
    char msg[16];
    sprintf(msg, "Bound: %d/6", bound);
    printCentered(1, msg);
}

// --- меню вайпа префов ---
void Display::showWipeMenu() {
    rawClear();
    printCentered(0, "Wipe preferences");
    printCentered(1, "press=sns 6s=ALL");
}

void Display::showSensorsWiped() {
    rawClear();
    printCentered(0, "Sensors wiped");
}

void Display::showPrefsWiped() {
    rawClear();
    printCentered(0, "Prefs wiped");
}

void Display::showWipeError() {
    rawClear();
    printCentered(0, "Wipe failed");
}

void Display::showBoundCount(int bound) {
    char boot_msg[17];
    sprintf(boot_msg, "Bound: %d/6", bound);
    printCentered(1, boot_msg);
}

void Display::showAdcError() {
    printCentered(1, "ADC ERROR 0x48");
}

// Один лок на всю последовательность: clear + «Network Restored» + IP.
void Display::showNetRestored(const String& ip) {
    if (i2c_.takeForever()) {
        lcd_.clear();
        lcd_.setCursor(0, 0); lcd_.print("Network Restored");
        lcd_.setCursor(0, 1); lcd_.print(ip);
        i2c_.give();
    }
}
