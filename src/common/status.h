#pragma once
#include <stdint.h>

// Маппинг результата измерения в символ/предупреждение — без обращения к LCD.
// Пороги передаются значениями, чтобы common не зависел от machine.
// Потребители: Orchestrator, NetTask.
namespace status {
uint8_t symbolFor(float r, float thr_service, float thr_good, float thr_bad);
bool tempWarn(float t);
}
