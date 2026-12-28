#include "machine/routine/RoutineEngine.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

RoutineEngine::RoutineEngine(Channels& channels, Sensors& sensors, Settings& settings, Results& results)
    : ch_(channels), sn_(sensors), st_(settings), res_(results) {}

// ============================================================================
// Сессия привязки целиком. Дизайн — в шапке RoutineEngine.h. Кратко:
//   режим автоматический (boundCount()==0 -> свежий, иначе с привязанными);
//   вход — чистый экран + плашка «SENSOR BINDING»;
//   «учтённые» адреса = снимок шины на входе; кандидат = на шине ∧ не учтён;
//   учтённый забывается после 2 тактов отсутствия (жест «переткнуть»);
//   свежий: интро + автопоследовательность 1..6 + пропуск кнопкой + автовыход 6/6;
//   с привязанными: без опустошения шины, цель = первый канал без сопоставимого
//   адреса на шине, дальше только кнопкой; перенос чистит источник («Rebind
//   CHn->CHm»), бинд на занятый канал вытесняет старый датчик; legacy-дубли
//   чистятся на входе; дубль «датчик на двух каналах» невозможен конструктивно.
// ============================================================================
void RoutineEngine::runBinding(const RoutineIo& io) {
    sn_.setBusy(true);   // шина занята привязкой — на всю сессию

    const bool fresh = (st_.boundCount() == 0);
    DeviceAddress accounted[CHANNELS_COUNT];
    uint8_t absent[CHANNELS_COUNT] = {0};   // такты отсутствия учтённого адреса
    int acc_cnt = 0;
    int target = 1;

    if (fresh) {
        // Интро: чистый экран + плашка, затем ожидание пустой шины.
        if (io.ui.intro) io.ui.intro();
        while (true) {
            SystemEvent checkEv;
            if (io.pollEvent(pdMS_TO_TICKS(500), &checkEv)) {
                if (checkEv.type == EV_ABORT_BINDING) {
                    finish(io, false);
                    return;
                }
                // не-ABORT (в т.ч. SKIP) съедается молча — нажатие в интро игнор.
            }
            sn_.beginBus();   // реинициализация шины каждые 500 мс
            if (sn_.deviceCount() == 0) break;
        }
        // Шина пуста — снимок пуст: все последующие появления кандидаты.
    } else {
        // Вход — ЧИСТЫЙ экран + плашка. Смешанный экран «номера каналов +
        // Plug CH 1» (остатки idle-вида под Plug) недопустим ни при каком входе.
        if (io.ui.header) io.ui.header();
        // Без опустошения шины (привязанные датчики «и так в памяти есть») —
        // снимаем состояние шины на входе; всё, что уже висело, учтено.
        acc_cnt = sn_.enumerate(accounted);
        dupCleanup(io);
        int first = firstMissingSlot(accounted, acc_cnt);
        target = (first > 0) ? first : 1;
    }

    if (io.ui.plug) io.ui.plug(target);

    while (true) {
        SystemEvent checkEv;
        if (io.pollEvent(pdMS_TO_TICKS(500), &checkEv)) {
            if (checkEv.type == EV_ABORT_BINDING) {
                finish(io, false);
                return;
            }
            if (checkEv.type == EV_BIND_SKIP) {
                // Пропуск канала: цель +1 с заворотом 6 -> 1 (в обоих режимах).
                target = (target >= CHANNELS_COUNT) ? 1 : target + 1;
                if (io.ui.plug) io.ui.plug(target);
                // fallthrough: кандидат, уже стоящий на шине, привяжется к новой
                // цели в этом же такте — оператор успевает переехать, пока датчик
                // «висит в воздухе» между тактами опроса.
            }
            // Прочие не-ABORT/SKIP события съедаются молча.
        }

        DeviceAddress addrs[CHANNELS_COUNT];
        int cnt = sn_.enumerate(addrs);

        // Учтённые, которых нет на шине 2 такта подряд, забываются: дальше их
        // повторное появление — кандидат (перетык). Двухтактный фильтр — от
        // глитчей перечисления 1-Wire (одиночное «моргнуло» перенос не открывает).
        for (int i = 0; i < acc_cnt; ) {
            bool present = false;
            for (int j = 0; j < cnt; j++) {
                if (memcmp(accounted[i], addrs[j], 8) == 0) { present = true; break; }
            }
            if (present) { absent[i] = 0; i++; }
            else if (++absent[i] >= 2) {
                for (int k = i; k < acc_cnt - 1; k++) {
                    memcpy(accounted[k], accounted[k + 1], 8);
                    absent[k] = absent[k + 1];
                }
                acc_cnt--;
                // i не сдвигаем: на это место съехал следующий.
            } else {
                i++;
            }
        }

        // Кандидаты = на шине ∧ не учтён. Ровно один — действуем; 0 или >=2 —
        // ждём («кто первый попался» не биндим).
        DeviceAddress cand[CHANNELS_COUNT];
        int cand_cnt = 0;
        for (int j = 0; j < cnt; j++) {
            if (!inAccounted(addrs[j], accounted, acc_cnt)) {
                memcpy(cand[cand_cnt], addrs[j], 8);
                cand_cnt++;
            }
        }
        if (cand_cnt != 1) continue;

        uint8_t* a = cand[0];
        int src = st_.slotOfAddress(a);

        if (fresh && src >= 0) {
            // Свежий режим: перепертый свой датчик — не событие (перенос возможен
            // только в режиме с привязанными). Учтём, чтобы не засорять выбор.
            if (!inAccounted(a, accounted, acc_cnt) && acc_cnt < CHANNELS_COUNT) {
                memcpy(accounted[acc_cnt], a, 8);
                absent[acc_cnt] = 0;
                acc_cnt++;
            }
            continue;
        }

        const bool moving = (src >= 0 && src != target - 1);
        if (moving) st_.clearSlot(src);        // перенос: сначала чистим источник
        st_.writeSlot(target - 1, a);          // добавить/заменить
        if (!inAccounted(a, accounted, acc_cnt) && acc_cnt < CHANNELS_COUNT) {
            memcpy(accounted[acc_cnt], a, 8);
            absent[acc_cnt] = 0;
            acc_cnt++;
        }

        if (moving) {
            if (io.ui.rebound) io.ui.rebound(src + 1, target);   // «Rebind CHn->CHm»
        } else if (io.ui.ok) {
            io.ui.ok(target);                    // «CHm OK!»
        }
        if (!st_.saveSlot(target - 1)) {         // во флеш сразу
            if (io.ui.nvsError) io.ui.nvsError(target);
            vTaskDelay(pdMS_TO_TICKS(1500));
            if (io.ui.title) io.ui.title();
        }
        vTaskDelay(pdMS_TO_TICKS(1000));         // пауза после привязки

        if (st_.boundCount() == CHANNELS_COUNT) {
            finish(io, true);                    // все 6 — автовыход (в обоих режимах)
            return;
        }

        if (fresh && target < CHANNELS_COUNT) {
            target++;                            // автопоследовательность до конца списка
        }
        // Режим с привязанными: цель сама НЕ переключается — только кнопкой.
        if (io.ui.plug) io.ui.plug(target);
    }
}

// Выход из сессии: финальные экраны и save-all (на стороне routine).
void RoutineEngine::finish(const RoutineIo& io, bool done) {
    if (done) {
        if (io.ui.fullDone) io.ui.fullDone();    // «Full bind done» + «Saving NVS...»
        bool save_ok = true;
        for (int i = 0; i < CHANNELS_COUNT; i++) {
            if (!st_.saveSlot(i)) save_ok = false;   // save-all
        }
        if (!save_ok) {
            if (io.ui.nvsSaveError) io.ui.nvsSaveError();
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
    } else {
        // Частичный выход НЕ трогает NVS: привязанные слоты уже во флеше.
        if (io.ui.partialDone) io.ui.partialDone(st_.boundCount());
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
    if (io.ui.clear) io.ui.clear();              // чистый экран каналов
    sn_.setBusy(false);                          // шина свободна
    SystemEvent res = {};
    res.type = done ? EV_BINDING_DONE : EV_BINDING_ABORTED;
    res.channel = st_.boundCount();
    io.sink(res);
}

// Чистка legacy-дублей (адрес записан в несколько слотов): остаётся первый
// слот, остальные освобождаются; однократное сообщение «DUP CHn=CHm».
// Уникальность «датчик <-> канал».
void RoutineEngine::dupCleanup(const RoutineIo& io) {
    bool any = false;
    int dn = 0, dm = 0;
    for (int n = 0; n < CHANNELS_COUNT; n++) {
        if (!st_.slotBound(n)) continue;
        for (int m = n + 1; m < CHANNELS_COUNT; m++) {
            if (!st_.slotBound(m)) continue;
            if (memcmp(st_.getSlot(n), st_.getSlot(m), 8) == 0) {
                st_.clearSlot(m);
                if (!any) { dn = n; dm = m; }
                any = true;
            }
        }
    }
    if (any) {
        if (io.ui.dup) io.ui.dup(dn + 1, dm + 1);
        vTaskDelay(pdMS_TO_TICKS(1500));
        if (io.ui.title) io.ui.title();
    }
}

// Первый канал, для которого на текущем состоянии шины нет сопоставимого
// адреса. Пустой слот — тоже «нет сопоставимого» (сопоставлять нечему).
// Все датчики на шине -> 0 (старт CH1).
int RoutineEngine::firstMissingSlot(const DeviceAddress* acc, int cnt) const {
    for (int n = 0; n < CHANNELS_COUNT; n++) {
        if (!st_.slotBound(n)) return n + 1;
        bool present = false;
        for (int i = 0; i < cnt; i++) {
            if (memcmp(st_.getSlot(n), acc[i], 8) == 0) { present = true; break; }
        }
        if (!present) return n + 1;
    }
    return 0;
}

bool RoutineEngine::inAccounted(const uint8_t* addr8, const DeviceAddress* acc, int cnt) const {
    for (int i = 0; i < cnt; i++) {
        if (memcmp(acc[i], addr8, 8) == 0) return true;
    }
    return false;
}

// Цикл скана: температуры, напряжение, DCIR и LED-индикация по каналам.
void RoutineEngine::runScan(const SystemEvent& cmd, const RoutineIo& io) {
    bool is_passive = (cmd.type == EV_START_PASSIVE_SCAN);
    SystemEvent resultEv = {};
    resultEv.type = EV_SCAN_COMPLETE;
    resultEv.channel = cmd.channel;

    // Реинициализация шины 1-Wire перед КАЖДЫМ сканом.
    sn_.setBusy(true); // шина занята сканом
    sn_.beginBus();

    // Конвертация с strong pullup.
    sn_.convertStrong();

    int start_ch = (cmd.channel == -1) ? 0 : cmd.channel;
    int end_ch   = (cmd.channel == -1) ? (CHANNELS_COUNT - 1) : cmd.channel;

    for (int ch = start_ch; ch <= end_ch; ch++) {
        SystemEvent uiEv = {EV_CHANNEL_CHECKING, ch};
        io.sink(uiEv);
        ch_.ledShow(ch, 255, 100, 0); // Желтый
        vTaskDelay(pdMS_TO_TICKS(2));
        // Чтение температуры с восстановлением шины при сбое
        float t = sn_.tempC(st_.getSlot(ch));
        bool slot_bound = st_.slotBound(ch);
        if (slot_bound && (t == DEVICE_DISCONNECTED_C || t == 85.0f)) {
            // -127 = шина не ответила, 85.0 = конвертация не завершилась.
            // Перезапуск шины + повтор цикла (тоже с подкачкой).
            sn_.beginBus();
            sn_.convertStrong();
            t = sn_.tempC(st_.getSlot(ch));
        }
        resultEv.temp_results[ch] = t;   // -127 пишется в результат как есть
        ch_.connect(ch, true);
        vTaskDelay(pdMS_TO_TICKS(st_.dt()));
        ch_.connect(ch);
        vTaskDelay(pdMS_TO_TICKS(15));

        float v_idle = sn_.readBusVoltage();
        resultEv.volt_results[ch] = v_idle;

        if (is_passive) {
            res_.take();
            resultEv.dcir_results[ch] = res_.dcir(ch);   // старый dcir из кэша
            res_.give();
        } else {

            // ПРОГРАММНЫЙ ПРЕДОХРАНИТЕЛЬ ОТ ПОЖАРА
            if (v_idle < 9.0f) {
                ch_.ledShow(ch, 255, 0, 0); // Красный
                vTaskDelay(pdMS_TO_TICKS(3));

                resultEv.dcir_results[ch] = ERROR_NO_BATTERY;
            } else {
                ch_.ledShow(ch, 255, 100, 0); // Желтый
                vTaskDelay(pdMS_TO_TICKS(2));

                ch_.gatePinOutput(ch);
                ch_.gateWrite(ch, true);
                vTaskDelay(pdMS_TO_TICKS(5));

                float v_ping = sn_.readBusVoltage();

                if (((v_idle - v_ping) > V_MAX_DIFF) || ((v_idle - v_ping)<0)) {   // перепад или рост напряжения — нет батареи
                    ch_.gateWrite(ch, false);
                    vTaskDelay(pdMS_TO_TICKS(5));

                    ch_.ledShow(ch, 255, 0, 0);
                    vTaskDelay(pdMS_TO_TICKS(1));

                    resultEv.dcir_results[ch] = ERROR_NO_BATTERY;
                } else {
                    vTaskDelay(pdMS_TO_TICKS(95));
                    float v_load = sn_.readBusVoltage();

                    ch_.gateWrite(ch, false);
                    vTaskDelay(pdMS_TO_TICKS(5));

                    float current = v_load / R_LOAD_OHMS;
                    float r = (v_idle - v_load) / current - R_CORRECTIVE_BASE - st_.corrective(ch);
                    resultEv.dcir_results[ch] = r;

                    // Красный при r > GOOD (не BAD!) — «service»-диапазон горит красным.
                    if ((r > st_.thresholdGood())
                        || (resultEv.temp_results[ch]>T_WARN_HOT)
                        || (resultEv.temp_results[ch]<T_WARN_COLD)) {
                        ch_.ledShow(ch, 255, 0, 0);
                    }
                    else {
                        ch_.ledShow(ch, 0, 255, 0);
                    }
                    vTaskDelay(pdMS_TO_TICKS(1));
                }
            }
        }
        ch_.connect(-1);   // сброс регистра перед следующим каналом обязателен
        vTaskDelay(pdMS_TO_TICKS(is_passive ? 50 : 500));
    }
    sn_.setBusy(false); // шина свободна
    io.sink(resultEv);
}
