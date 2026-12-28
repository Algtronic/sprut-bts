#pragma once
#include <SPI.h>
#include "common/config.h"

// Инициализация SPI: SR и W5500 соосны (факт железа, не абстракция).
// CS отцеплен от аппаратного SPI (-1 в begin).
// Дисциплина транзакций: каждая последовательность SR атомарна внутри
// SPI.beginTransaction(SPISettings(500000, MSBFIRST, SPI_MODE0));
// Ethernet-библиотека держит свои транзакции, отдельный мьютекс не вводить.
class BusSpi {
public:
    void begin();   // SPI.begin(SCK, MISO, MOSI, -1)
};
