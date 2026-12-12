/* hmglue/Arduino.h - what gpsdo_holdmodel.cpp takes from the core and from
 * FreeRTOS, for holdglue_test.cpp: a clock the test drives, a console that is
 * recorded, locks that are always granted. */
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
extern uint32_t g_ms;
static inline uint32_t millis() { return g_ms; }
typedef void *SemaphoreHandle_t;
#define pdTRUE  1
#define pdMS_TO_TICKS(x) (x)
static inline int  xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return pdTRUE; }
static inline int  xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
static inline void vTaskDelay(uint32_t) {}
static inline void vTaskSuspendAll(void) {}
static inline int  xTaskResumeAll(void) { return 0; }
static inline char *dtostrf(double v, signed char w, unsigned char p, char *s) { sprintf(s, "%*.*f", w, p, v); return s; }
struct Console {
    std::vector<std::pair<uint32_t, std::string>> lines;
    void println(const char *s) { lines.push_back({g_ms, s}); }
    int count(const char *n) const { int k = 0; for (auto &l : lines) if (l.second.find(n) != std::string::npos) k++; return k; }
    const std::string *last(const char *n) const {
        for (auto it = lines.rbegin(); it != lines.rend(); ++it) if (it->second.find(n) != std::string::npos) return &it->second;
        return nullptr;
    }
    void dump() const { for (auto &l : lines) printf("      %10.1f s  %s\n", l.first / 1000.0, l.second.c_str()); }
};
extern Console OUT_SERIAL;
