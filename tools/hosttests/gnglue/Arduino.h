/* gnglue/Arduino.h - what gpsdo_gnss.cpp takes from the core and FreeRTOS,
 * for gnssglue_test.cpp: a clock the test drives, the receiver's UART as a
 * byte queue the test reads, a console that is recorded. */
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
extern uint32_t g_ms;
static inline uint32_t millis() { return g_ms; }
#define pdMS_TO_TICKS(x) (x)
static inline void vTaskDelay(uint32_t) {}
/* The scheduler's state, and how often the tasks were held off: MON-VER is
 * read before the scheduler too, where vTaskSuspendAll() must not be called
 * (build 72). */
#define taskSCHEDULER_NOT_STARTED 1
#define taskSCHEDULER_RUNNING     2
extern int g_sched, g_suspends;
static inline void vTaskSuspendAll(void) { g_suspends++; }
static inline int  xTaskResumeAll(void) { return 0; }
static inline int xTaskGetSchedulerState(void) { return g_sched; }
struct Uart {
    std::vector<uint8_t> tx;              /* what the firmware sent */
    std::vector<uint32_t> when;           /* and when, one entry per write */
    size_t write(const uint8_t *b, size_t n) { tx.insert(tx.end(), b, b + n); when.push_back(g_ms); return n; }
    void flush() {}
};
extern Uart Serial1;
struct Console {
    std::vector<std::pair<uint32_t, std::string>> lines;
    void println(const char *s) { lines.push_back({g_ms, s}); }
    int count(const char *n) const { int k = 0; for (auto &l : lines) if (l.second.find(n) != std::string::npos) k++; return k; }
    void dump() const { for (auto &l : lines) printf("      %10.1f s  %s\n", l.first / 1000.0, l.second.c_str()); }
};
extern Console OUT_SERIAL;
