#pragma once
#include <Arduino.h>
#include <Ethernet.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Жизнь W5500: MAC из eFuse, init, bring-up с ожиданием линка, maintain,
// диагноз смерти. Владелец server-объекта.
//
// Повторный Ethernet.begin() в recovery закрывает сокеты — семантика
// Ethernet 2.0.2; server.begin() зовётся после КАЖДОГО успешного
// Ethernet.begin().
class NetLink {
public:
    // Цикл старта: попытка 1 терпеливая (линк до 20 с — медленный PHY),
    // попытка 2 короткая (линк до 5 с); дальше бесконечный автоповтор
    // в NetTask::recoveryStep.
    static const uint8_t  NET_START_ATTEMPTS  = 2;     // попыток на стартовом экране
    static const uint32_t NET_START_RETRY_MS  = 2000;  // пауза между попытками старта
    static const uint32_t NET_LINK_WAIT_MS    = 20000; // ожидание линка в 1-й попытке (медленный PHY)
    static const uint32_t NET_RETRY_LINK_MS   = 5000;  // ожидание линка в остальных попытках

    NetLink();

    void beginPins();          // CS OUTPUT + HIGH
    void fillMacFromEfuse();   // MAC[3..5] из eFuse — уникальный MAC на устройство
    void init();               // Ethernet.init(W5500_CS_PIN)

    // Полный цикл: ждём физический линк -> DHCP -> слушающий сокет -> контроль IP.
    // link_wait_ms — сколько ждать линка (на старте терпеливо, в задаче — короче).
    bool bringUp(uint32_t link_wait_ms);

    bool linkUp() const;       // Ethernet.linkStatus() == LinkON
    bool isDead();             // диагноз смерти: link DOWN, чип не на шине или IP пустой
    void maintain();           // продление DHCP-lease

    bool isUp() const { return net_up_; }
    void setUp(bool up) { net_up_ = up; }

    const uint8_t* mac() const { return mac_; }
    String ipString();         // Ethernet.localIP() строкой — для экранов
    EthernetClient accept() { return server_.available(); }

private:
    byte mac_[6];              // префикс 02:08:DC + eFuse
    class ESP32EthernetServer : public EthernetServer {
    public:
        ESP32EthernetServer(uint16_t port) : EthernetServer(port) {}
        void begin(uint16_t port = 0) override { EthernetServer::begin(); }
    };
    ESP32EthernetServer server_;
    bool net_up_ = false;      // сеть жива (IP получен, сервер слушает)
};
