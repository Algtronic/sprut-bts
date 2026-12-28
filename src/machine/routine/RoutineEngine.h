#pragma once
#include "common/config.h"
#include "common/events.h"
#include "common/Results.h"
#include "machine/channels/Channels.h"
#include "machine/sensors/Sensors.h"
#include "machine/storage/Settings.h"

// ============================================================================
// Сессия привязки (binding): один вызов runBinding() в routine-потоке, от
// входа до выхода. Orchestrator — роутер кнопок (SKIP/ABORT в очередь
// routine-задачи), отчётов о выходе и меню вайпа префов.
//
// РЕЖИМ выбирается автоматически по числу привязанных слотов на входе
// (руками не выбирается и посреди сессии не меняется):
//   boundCount() == 0 -> СВЕЖИЙ; иначе -> РЕЖИМ С ПРИВЯЗАННЫМИ.
//
// ЭКРАН ВХОДА: сессия ВСЕГДА начинается с чистого экрана + плашки
// «SENSOR BINDING» сверху (свежий — интро «Disconnect ALL!», с привязанными —
// только плашка). Смешанный экран «номера каналов + Plug CH 1» недопустим
// ни при каком входе.
//
// «УЧТЁННЫЕ» адреса (accounted): снимок шины на входе; кандидат = адрес на
// шине, которого нет среди учтённых; учтённый адрес забывается после 2 тактов
// подряд отсутствия на шине (1 с: человеческий перетык успевает, глитч чтения
// ROM — нет), после чего повторное появление — снова кандидат. Так работает
// жест «переткнуть датчик»: и для новых, и для перепривязки уже привязанных.
// После действия над кандидатом (бинд/перенос/перезапись/игнор) адрес снова
// учтён, пока не исчезнет с шины. Правило «ровно один кандидат»: 0 или >=2 —
// ждём.
//
// СВЕЖИЙ РЕЖИМ: интро «SENSOR BINDING / Disconnect ALL!» + ожидание пустой
// шины, затем CH1..CH6: привязал — цель сама +1 до конца списка; короткое
// нажатие — принудительный пропуск (без бинда); все 6 — автовыход; не все —
// выход удержанием (VERY_LONG/HOLD_6S). Перепривязка уже привязанного
// игнорируется (случайный перенос при перетыке контакта невозможен);
// перепривязка в свежем режиме не нужна: после конца сессии и перезапуска
// слоты уже привязаны — сработает режим с привязанными.
//
// РЕЖИМ С ПРИВЯЗАННЫМИ: БЕЗ опустошения шины (привязанные датчики «и так в
// памяти есть»). Цель по умолчанию — первый канал, для которого на шине нет
// сопоставимого адреса (пустой слот — тоже «нет сопоставимого»; все на шине —
// старт с CH1); дальше цель ТОЛЬКО кнопкой (цикл 1..6 -> 1), сама не
// переключается. Кандидат:
//   не привязан            -> новый, бинд в цель;
//   привязан к цели        -> перезапись (переткнул свой же);
//   привязан к CHn != цель -> ПЕРЕНОС: источник очищается (RAM+NVS), экран
//                             «Rebind CHn->CHm» (текст «CHn rebound to CHm»
//                             в 16 колонок не влезает).
// Бинд на занятый канал вытесняет его старый датчик (тот отвязывается).
// Итого дубль «датчик на двух каналах» невозможен конструктивно.
//
// ДУБЛИ В LEGACY NVS (адрес записан в два слота) чистятся на входе режима
// с привязанными: остаётся первый слот, остальные очищаются, экран
// «DUP CHn=CHm».
//
// NVS: слот пишется во флеш сразу после бинда (OK -> [NVS ERR -> 1500 мс ->
// плашка] -> 1000 мс); финал — «Full bind done» + save-all + «NVS Save
// Error!»; частичный выход — «Partial bind ok» + «Bound: n/6»; аборт NVS не
// трогает. Экраны рисует routine-задача через RoutineUi-колбэки (реализация —
// в RoutineTask поверх Display; нулевые указатели не зовутся).
//
// Скан: beginBus каждые 500 мс; 85.0 — один повтор чтения; LED красный
// при r>good; passive отдаёт старый dcir; busy — volatile; -127 пишется в
// кэш как есть; рост напряжения = нет батареи; poll съедает любой
// не-ABORT/SKIP event молча.
// ============================================================================

// Экранные колбэки сессии привязки: отрисовка — на стороне routine-задачи.
struct RoutineUi {
    void (*intro)();                    // clear + плашка + «Disconnect ALL!» (свежий)
    void (*header)();                   // clear + плашка (вход при привязанных) — v3.1
    void (*plug)(int n);                // «Plug CH n»
    void (*ok)(int n);                  // «CHn OK!»
    void (*rebound)(int from, int to);  // «Rebind CHn->CHm»
    void (*nvsError)(int n);            // «NVS ERR CHn»
    void (*title)();                    // плашка в строке 0 (восстановление после NVS ERR)
    void (*fullDone)();                 // «Full bind done» + «Saving NVS...»
    void (*nvsSaveError)();             // «NVS Save Error!»
    void (*partialDone)(int bound);     // «Partial bind ok» + «Bound: b/6»
    void (*dup)(int n, int m);          // «DUP CHn=CHm»
    void (*clear)();                    // чистый экран каналов «1 2 3 4 5 6»
};

struct RoutineIo {
    bool (*sink)(const SystemEvent&);                      // timeout-0 в orchestratorQueue
    bool (*pollEvent)(uint32_t wait_ms, SystemEvent* out); // xQueueReceive(очереди routine-задачи, ms)
    RoutineUi ui;                                          // экраны сессии привязки
};

class RoutineEngine {
public:
    RoutineEngine(Channels& channels, Sensors& sensors, Settings& settings, Results& results);

    // Вся сессия привязки: вход (режим/чистый экран/снимок/дубли) -> цикл
    // привязки -> автовыход (6/6) или частичный выход. Возврат — только по выходу.
    void runBinding(const RoutineIo& io);

    // Скан: cmd.type == EV_START_PASSIVE_SCAN -> пассивный; ЛЮБОЙ другой
    // тип — активный скан (диспетчер RoutineTask пускает сюда только
    // SCAN/PASSIVE, «мусор» до сюда не доходит).
    void runScan(const SystemEvent& cmd, const RoutineIo& io);

private:
    bool inAccounted(const uint8_t* addr8, const DeviceAddress* acc, int cnt) const;
    int firstMissingSlot(const DeviceAddress* acc, int cnt) const;
    void dupCleanup(const RoutineIo& io);
    void finish(const RoutineIo& io, bool done);

    Channels& ch_;
    Sensors& sn_;
    Settings& st_;
    Results& res_;
};
