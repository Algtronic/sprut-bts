#pragma once
// ==============================================================================
// ФИНАЛЬНАЯ РАСПИНОВКА И НАСТРОЙКИ (LUATOS ESP32-C3)
// ==============================================================================
#define CHANNELS_COUNT 6
#define ERROR_NO_BATTERY (-1.0f)

#define R_LOAD_OHMS 1.0f
#define VOLTAGE_DIVIDER_COEFF 4.9603960396f
#define R_CORRECTIVE_BASE 0.0018f

#define V_MAX_DIFF 1.0f

#define T_WARN_HOT 40.0f
#define T_WARN_COLD 0.0f

#define T_CRIT_HOT 45.0f
#define T_CRIT_COLD -10.0f

// Чистые I2C
#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 5

// Системные пины (подтянуты в HIGH)
#define ONEWIRE_PIN 8
#define BTN_START_PIN 9

// SPI Шина (Только безопасные пины)
#define SPI_MOSI_PIN 7
#define SPI_MISO_PIN 19
#define SPI_SCK_PIN  18

// Управление SPI (Тихие пины)
#define W5500_CS_PIN 2
#define SR_LATCH_PIN 10

#define SR_DATA_PIN  SPI_MOSI_PIN
#define SR_CLOCK_PIN SPI_SCK_PIN

// Синхронизированные пины мосфетов (0, 1, 3 должны иметь резистор 10кОм на GND)
const int GATE_PINS[CHANNELS_COUNT] = {3, 6, 13, 12, 1, 0};
