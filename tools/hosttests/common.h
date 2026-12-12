/* common.h - the little of Arduino and FreeRTOS the extracted code touches,
 * with a clock the test drives and a console that is recorded. */
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

static uint32_t g_ms = 1000u;                       /* the test's millis() */
static inline uint32_t millis() { return g_ms; }

typedef void *SemaphoreHandle_t;
typedef void *EventGroupHandle_t;
typedef uint32_t EventBits_t;
#define pdTRUE  1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
/* A lock is granted unless the test says otherwise: g_take_ok, when set, sees
 * every take and may refuse it, the way a busy mutex times out. */
static bool (*g_take_ok)(SemaphoreHandle_t) = nullptr;
static int xSemaphoreTake(SemaphoreHandle_t h, uint32_t) { return (!g_take_ok || g_take_ok(h)) ? pdTRUE : pdFALSE; }
static int xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
static EventBits_t g_evt;
static EventGroupHandle_t xSysEvents;
static EventBits_t xEventGroupGetBits(EventGroupHandle_t) { return g_evt; }
static EventBits_t xEventGroupClearBits(EventGroupHandle_t, EventBits_t b) { g_evt &= ~b; return g_evt; }
#define taskYIELD() ((void)0)
#define LOW  0
#define HIGH 1

/* The console: every line kept, with the time it was printed. */
struct Console {
    std::vector<std::pair<uint32_t, std::string>> lines;
    std::string cur;
    void print(const char *s) { cur += s; }
    void print(int v) { cur += std::to_string(v); }
    void print(double v, int d) { char b[32]; snprintf(b, sizeof b, "%.*f", d, v); cur += b; }
    void println(const char *s) { cur += s; lines.push_back({g_ms, cur}); cur.clear(); }
    void println(double v, int d) { print(v, d); println(""); }
    int count(const char *needle) const {
        int n = 0; for (auto &l : lines) if (l.second.find(needle) != std::string::npos) n++; return n;
    }
    uint32_t first(const char *needle) const {
        for (auto &l : lines) if (l.second.find(needle) != std::string::npos) return l.first;
        return 0xFFFFFFFFu;
    }
    void dump() const { for (auto &l : lines) printf("      %10.1f s  %s\n", l.first / 1000.0, l.second.c_str()); }
};
static Console OUT_SERIAL;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
