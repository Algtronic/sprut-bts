# SPRUT-BTS
<p align="center">
<img src="Images/Main-front.jpg" width="400" alt="Main">
</p>
<p align="center">
<img src="Images/Satellite.jpg" width="400" alt="Satellite">
</p>
<details>
<summary><b>🇬🇧 English</b></summary>

## What it is

SPRUT-BTS is a firmware for a 6-channel battery cell testing station built on ESP32-C3 (Luatos board). The device measures the internal resistance (DCIR), voltage and temperature of battery cells, indicates the result per channel with WS2812 LEDs on a 16x2 LCD, and exposes a JSON HTTP API over Ethernet for monitoring systems (Zabbix-style discovery included).

## Hardware

- ESP32-C3, W5500 Ethernet module (SPI), unique per-device MAC from the chip eFuse.
- ADS1115 ADC (I2C, 0x48) — battery voltage through a voltage divider, single-ended CH0.
- DS18B20 temperature sensors on OneWire, with strong-pullup conversion and fuzzy ROM matching against bound addresses.
- LCD 16x2 (I2C, 0x27) — channel status symbols, binding screens, network status.
- WS2812 LED per channel (driven over channel gate pins) — yellow/red/green indication.
- Shift register (SPI, 32-bit cascade) — relay and measurement line switching per channel.
- One start button with a gesture ladder: press, 5–6 s (VERY_LONG), 6–12 s (HOLD_6S), >12 s (HOLD_12S — wipe menu).

## Functionality

- **Measurement scan** (all channels or a single one): per-channel temperature read, relay connection for the configured delay, idle/ping/load voltage sequence, DCIR computed against per-channel corrective coefficients with service/good/bad thresholds; software fire-protection fuse cuts the channel off if the battery voltage is missing or collapses.
- **Passive scan** — temperature and voltage only, last DCIR is kept.
- **Sensor binding (binding session)** — DS18B20 sensors are bound to channels and stored in NVS (`sprut_calib`). Two automatic modes: fresh (guided CH1..CH6 sequence) and already-bound (no bus purge, sensor swap by re-plug, rebind moves a sensor between channels with the source slot cleared). Duplicate addresses are cleaned up on entry.
- **Wipe menu** (hold 12 s): short press wipes sensor bindings only, 6 s hold wipes all preferences (thresholds, delay, correctives) back to defaults.
- **HTTP API** (JSON): `/api/telemetry`, `/api/last_scan`, `/api/discovery`, `/api/nvs`, `/api/measure?ch=N`, `/api/measure/all`, `/api/measure/passive`, `/api/delay`, `/api/corrective`, `/api/threshold`, `/api/onewire_scan` (bus integrity percentage + fuzzy matching of found ROMs to bound slots).
- Network auto-recovery: link/chip/IP diagnosis every 2 s, DHCP lease renewal, 2 start attempts with a patient first link wait.

## Architecture

FreeRTOS tasks: `RoutineTask` (measurement engine and binding session), `Orchestrator` (event router: button gestures, wipe menu, web commands), `NetTask` (HTTP server and network recovery). Code is layered:

```
src/common/         — pin map, events, results cache, status mapping
src/drivers/        — BusI2c (+bus recovery), BusOneWire, BusSpi
src/machine/        — channels/ (shift register, gates, LEDs), sensors/ (ADC, 1-Wire),
                      routine/ (scan + binding engine), storage/ (settings + NVS)
src/interface/      — human/ (Display, Button), net/ (NetLink, Http)
src/orchestrator/   — Orchestrator, RoutineTask, NetTask
```

## Repository layout

```
src/          — firmware source
test/host/    — native (x86) simulation stand: fakes/shim for Arduino & FreeRTOS,
                monolithic reference copy, differential test suite
3DModels/     — 3D models of the device
Circuitry/    — schematics and PCB routing
Images/       — photos of the device
```

## Build & test

- Firmware build: `pio run` (PlatformIO, espressif32 6.9.0, esp32-c3-devkitc-02).
- Simulation: `test/host/run_sim.sh && test/host/simrun` — 31 checks, differential comparison against the monolithic reference (hardware trace, events and virtual time byte-for-byte).

</details>

<details>
<summary><b>🇷🇺 Русский</b></summary>

## Что это

SPRUT-BTS — прошивка автономного стенда проверки аккумуляторных элементов на 6 каналов, построенная на ESP32-C3 (плата Luatos). Прибор измеряет внутреннее сопротивление (DCIR), напряжение и температуру элементов, показывает результат по каждому каналу на WS2812-светодиодах и LCD 16x2, а через Ethernet отдаёт JSON HTTP API для систем мониторинга (включая discovery в стиле Zabbix).

## Железо

- ESP32-C3, Ethernet-модуль W5500 (SPI), уникальный MAC из eFuse чипа.
- АЦП ADS1115 (I2C, 0x48) — напряжение батареи через делитель, single-ended CH0.
- Датчики температуры DS18B20 на OneWire: конвертация с сильной подкачкой, fuzzy-сверка ROM с привязанными адресами.
- LCD 16x2 (I2C, 0x27) — символы состояния каналов, экраны привязки, статус сети.
- WS2812-светодиод на канал (управление через пины затворов) — жёлтая/красная/зелёная индикация.
- Сдвиговый регистр (SPI, каскад 32 бита) — коммутация реле и измерительных линий каналов.
- Одна стартовая кнопка с лестницей жестов: нажатие, 5–6 c (VERY_LONG), 6–12 c (HOLD_6S), >12 c (HOLD_12S — меню вайпа).

## Функциональность

- **Скан измерений** (все каналы или один): чтение температуры, подключение реле на заданную задержку, последовательность напряжений idle/ping/нагрузка, DCIR с пер-канальными коррективами и порогами service/good/bad; программный предохранитель отключает канал, если батарея отсутствует или напряжение проседает.
- **Пассивный скан** — только температура и напряжение, прошлый DCIR сохраняется.
- **Привязка датчиков (сессия привязки)** — датчики DS18B20 привязываются к каналам и хранятся в NVS (`sprut_calib`). Два автоматических режима: свежий (пошаговая привязка CH1..CH6) и режим с привязанными (без опустошения шины, замена датчика перетыком, перенос датчика между каналами с очисткой исходного слота). Дубли адресов чистятся на входе.
- **Меню вайпа** (удержание 12 c): короткое нажатие стирает только привязку датчиков, удержание 6 c — все настройки (пороги, задержку, коррективы) с возвратом к дефолтам.
- **HTTP API** (JSON): `/api/telemetry`, `/api/last_scan`, `/api/discovery`, `/api/nvs`, `/api/measure?ch=N`, `/api/measure/all`, `/api/measure/passive`, `/api/delay`, `/api/corrective`, `/api/threshold`, `/api/onewire_scan` (процент целостности шины + fuzzy-сверка найденных ROM с привязанными слотами).
- Автовосстановление сети: диагностика линк/чип/IP раз в 2 c, продление DHCP-lease, 2 попытки старта с терпеливым ожиданием линка в первой.

## Архитектура

Задачи FreeRTOS: `RoutineTask` (движок измерений и сессия привязки), `Orchestrator` (роутер событий: жесты кнопки, меню вайпа, веб-команды), `NetTask` (HTTP-сервер и восстановление сети). Код послойно:

```
src/common/         — распиновка, события, кэш результатов, маппинг статуса
src/drivers/        — BusI2c (+восстановление шины), BusOneWire, BusSpi
src/machine/        — channels/ (сдвиговый регистр, затворы, LED), sensors/ (АЦП, 1-Wire),
                      routine/ (скан + движок привязки), storage/ (настройки + NVS)
src/interface/      — human/ (Display, Button), net/ (NetLink, Http)
src/orchestrator/   — Orchestrator, RoutineTask, NetTask
```

## Структура репозитория

```
src/          — исходники прошивки
test/host/    — нативный (x86) стенд симуляции: фейки/шим Arduino и FreeRTOS,
                копия монолита-эталона, дифференциальный набор проверок
3DModels/     — 3D-модели устройства
Circuitry/    — схемы и трассировка плат
Images/       — фото устройства
```

## Сборка и тесты

- Сборка прошивки: `pio run` (PlatformIO, espressif32 6.9.0, esp32-c3-devkitc-02).
- Симуляция: `test/host/run_sim.sh && test/host/simrun` — 31 проверка, дифференциальное сравнение с монолитом-эталоном (трейс аппаратных операций, события и виртуальное время совпадают байт-в-байт).

</details>
