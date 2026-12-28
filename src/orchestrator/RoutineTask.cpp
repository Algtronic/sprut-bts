#include "orchestrator/RoutineTask.h"
#include "interface/human/Display.h"

RoutineTask* RoutineTask::self_ = nullptr;

void RoutineTask::begin(UBaseType_t queue_depth) {
    self_ = this;
    queue_ = xQueueCreate(queue_depth, sizeof(SystemEvent));
}

void RoutineTask::start(UBaseType_t prio, uint32_t stack_words) {
    xTaskCreate(trampoline, "RoutineTask", stack_words, this, prio, nullptr);
}

void RoutineTask::post(const SystemEvent& ev) {
    xQueueSend(queue_, &ev, 0);
}

void RoutineTask::setOrchestratorSink(bool (*sink)(const SystemEvent&)) {
    sink_ = sink;
}

void RoutineTask::trampoline(void* p) {
    static_cast<RoutineTask*>(p)->run();
}

[[noreturn]] void RoutineTask::run() {
    SystemEvent ev{};
    while (true) {
        if (xQueueReceive(queue_, &ev, portMAX_DELAY)) {
            runOnce(ev);
        }
    }
}

// sink: отчёты в orchestratorQueue с timeout-0.
bool RoutineTask::sinkTramp(const SystemEvent& ev) {
    return self_ && self_->sink_ ? self_->sink_(ev) : false;
}

// poll: xQueueReceive(очереди routine-задачи, ms) — включая съедание
// не-ABORT событий внутри RoutineEngine.
bool RoutineTask::pollTramp(uint32_t wait_ms, SystemEvent* out) {
    return self_ && self_->pollImpl(wait_ms, out);
}

bool RoutineTask::pollImpl(uint32_t wait_ms, SystemEvent* out) {
    return (xQueueReceive(queue_, out, pdMS_TO_TICKS(wait_ms)) == pdTRUE);
}

// Экраны сессии привязки — трамплины на Display. Вызываются из
// routine-потока; Display сам берёт i2cMutex на каждую операцию.
void RoutineTask::uiIntroTramp() {
    if (self_ && self_->display_) self_->display_->showBindIntro();
}
void RoutineTask::uiHeaderTramp() {
    if (self_ && self_->display_) self_->display_->showBindHeader();
}
void RoutineTask::uiPlugTramp(int n) {
    if (self_ && self_->display_) self_->display_->showPlugChannel(n);
}
void RoutineTask::uiOkTramp(int n) {
    if (self_ && self_->display_) self_->display_->showChannelOk(n);
}
void RoutineTask::uiReboundTramp(int from, int to) {
    if (self_ && self_->display_) self_->display_->showRebound(from, to);
}
void RoutineTask::uiNvsErrorTramp(int n) {
    if (self_ && self_->display_) self_->display_->showNvsError(n);
}
void RoutineTask::uiTitleTramp() {
    if (self_ && self_->display_) self_->display_->showBindTitle();
}
void RoutineTask::uiFullDoneTramp() {
    if (self_ && self_->display_) self_->display_->showFullBindDone();
}
void RoutineTask::uiNvsSaveErrorTramp() {
    if (self_ && self_->display_) self_->display_->showNvsSaveError();
}
void RoutineTask::uiPartialDoneTramp(int bound) {
    if (self_ && self_->display_) self_->display_->showPartialBindDone(bound);
}
void RoutineTask::uiDupTramp(int n, int m) {
    if (self_ && self_->display_) self_->display_->showDupChans(n, m);
}
void RoutineTask::uiClearTramp() {
    if (self_ && self_->display_) self_->display_->clearChannels();
}

RoutineIo RoutineTask::makeIo() {
    RoutineIo io;
    io.sink = &RoutineTask::sinkTramp;
    io.pollEvent = &RoutineTask::pollTramp;
    io.ui.intro = &RoutineTask::uiIntroTramp;
    io.ui.header = &RoutineTask::uiHeaderTramp;
    io.ui.plug = &RoutineTask::uiPlugTramp;
    io.ui.ok = &RoutineTask::uiOkTramp;
    io.ui.rebound = &RoutineTask::uiReboundTramp;
    io.ui.nvsError = &RoutineTask::uiNvsErrorTramp;
    io.ui.title = &RoutineTask::uiTitleTramp;
    io.ui.fullDone = &RoutineTask::uiFullDoneTramp;
    io.ui.nvsSaveError = &RoutineTask::uiNvsSaveErrorTramp;
    io.ui.partialDone = &RoutineTask::uiPartialDoneTramp;
    io.ui.dup = &RoutineTask::uiDupTramp;
    io.ui.clear = &RoutineTask::uiClearTramp;
    return io;
}

// Диспетчер (см. RoutineTask.h): привязка — вся сессия одним вызовом,
// скан — измерительный цикл без изменений, остальное съедается.
void RoutineTask::runOnce(const SystemEvent& ev) {
    RoutineIo io = makeIo();

    // Вся сессия привязки: от входа до выхода в этом вызове.
    if (ev.type == EV_START_BINDING) {
        engine_->runBinding(io);
        return;
    }

    // Просроченные команды привязки вне сессии — съесть молча
    // (чужой event не исполняется как скан).
    if (ev.type == EV_BIND_SKIP || ev.type == EV_ABORT_BINDING) {
        return;
    }

    // Скан.
    if (ev.type == EV_START_SCAN || ev.type == EV_START_PASSIVE_SCAN) {
        engine_->runScan(ev, io);
        return;
    }

    // Прочее (мусор) — молча.
}
