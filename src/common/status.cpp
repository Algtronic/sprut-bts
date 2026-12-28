#include "common/status.h"
#include "common/config.h"

namespace status {

// Маппинг сопротивления в символ LCD: '-' — нет батареи, 2/1/0 — пороги
// bad/good/service, '?' — ниже service.
uint8_t symbolFor(float r, float thr_service, float thr_good, float thr_bad) {
    if (r == ERROR_NO_BATTERY) return '-';
    else if (r > thr_bad) return 2;
    else if (r > thr_good) return 1;
    else if (r > thr_service) return 0;
    else return '?';
}

// Предупреждение о выходе температуры за рабочий диапазон.
bool tempWarn(float t) {
    return (t > T_WARN_HOT) || (t < T_WARN_COLD);
}

} // namespace status
