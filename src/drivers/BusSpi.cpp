#include "drivers/BusSpi.h"

void BusSpi::begin() {
    SPI.begin(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN, -1);
}
