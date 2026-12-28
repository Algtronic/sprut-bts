#include "interface/net/NetLink.h"
#include "common/config.h"

NetLink::NetLink() : server_(80) {
    // MAC для DHCP: уникален на устройство — локально-администрируемый
    // префикс 02:08:DC + байты eFuse ESP32 (MAC[3..5]). Константный MAC на
    // всех платах даёт ARP-конфликт двух приборов в одной LAN (рандомные
    // обрывы). ВАЖНО: ESP.getEfuseMac() кладёт MAC[0..5] в little-endian,
    // уникальные байты — это ef>>24 / ef>>32 / ef>>40.
    mac_[0] = 0x02; mac_[1] = 0x08; mac_[2] = 0xDC;
    mac_[3] = 0x00; mac_[4] = 0x00; mac_[5] = 0x00;
}

void NetLink::beginPins() {
    pinMode(W5500_CS_PIN, OUTPUT);
    digitalWrite(W5500_CS_PIN, HIGH);
}

// MAC из eFuse чипа — уникален на устройство. Заполняется ДО первого
// Ethernet.begin().
void NetLink::fillMacFromEfuse() {
    uint64_t ef = ESP.getEfuseMac(); // little-endian, уникальны байты >>24/>>32/>>40
    mac_[3] = (uint8_t)(ef >> 24);
    mac_[4] = (uint8_t)(ef >> 32);
    mac_[5] = (uint8_t)(ef >> 40);
}

void NetLink::init() {
    Ethernet.init(W5500_CS_PIN);
}

// Полный цикл bring-up: физический линк -> DHCP -> слушающий сокет -> контроль IP.
bool NetLink::bringUp(uint32_t link_wait_ms) {
    uint32_t t0 = millis();
    while (Ethernet.linkStatus() != LinkON) {
        if (millis() - t0 >= link_wait_ms) return false; // линка нет — DHCP бессмыслен
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (Ethernet.begin(mac_, 4000, 2000) != 1) return false;
    server_.begin();
    return (Ethernet.localIP()[0] != 0);
}

bool NetLink::linkUp() const {
    return (Ethernet.linkStatus() == LinkON);
}

// «Сеть умерла»: link DOWN, ИЛИ чип пропал с шины (NoHardware), ИЛИ IP пустой.
// Проверка LinkOFF || localIP()[0]==0 не ловила NoHardware с мусорным IP.
bool NetLink::isDead() {
    return (Ethernet.linkStatus() == LinkOFF)
        || (Ethernet.hardwareStatus() == EthernetNoHardware)
        || (Ethernet.localIP()[0] == 0);
}

void NetLink::maintain() {
    Ethernet.maintain();
}

String NetLink::ipString() {
    return Ethernet.localIP().toString();
}
