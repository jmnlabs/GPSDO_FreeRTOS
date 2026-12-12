/* railwatch_test.cpp - the rail-to-rail watch (health_watch_loop, build 65),
 * run against the firmware's own gpsdo_health.cpp.
 *
 * WHY THIS EXISTS
 * ---------------
 * The watch has one job and two ways to fail at it. It must speak when a loop
 * goes from one end of the DAC to the other with no lock in between - build
 * 64's first start did that for an hour and a half and nothing said so - and
 * it must stay quiet through everything a loop does honestly: a pull-in from
 * far off that sits against one end for minutes, a correction that touches the
 * same end twice, a lock between two ends, a change of algorithm, and a code
 * the operator puts at either end with SP, which is not the loop's doing.
 * Each of those is played here, one second at a time, through the firmware's
 * file.
 *
 * Usage: tools/railwatch/run.sh      (exit status 1 if any check fails)
 */
#include <Arduino.h>
#include <FreeRTOS.h>
#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_algorithms.h"
#include "gpsdo_health.h"
#include <cstdio>
#include <cmath>

/* ---- what gpsdo_health.cpp links against ------------------------------- */
CtrlData_t   gCtrl;
LticParams_t g_ltic;
PidParams_t  g_pid[10];
bool         g_lars_locked = false;
volatile bool g_test_mode  = false;     /* TEST (build 72): not under test here */
EventGroupHandle_t xSysEvents = (EventGroupHandle_t)0;
unsigned long g_sim_ms = 0;
static bool s_kf_lock = false;
bool kf_locked(void)    { return s_kf_lock; }
bool mlacc_locked(void) { return false; }

/* ---- driving it ----------------------------------------------------------- */
static uint32_t s_t = 0;                    /* seconds */
static uint16_t s_pin = 42429;              /* on the pin: the loop's last code, or SP's */
static void second(uint16_t code)           /* one loop step, from s_pin to code */
{
    s_t++; g_sim_ms = (unsigned long)s_t * 1000UL;
    health_watch_loop(s_pin, code, gCtrl.active_algo);
    s_pin = code;
}
/* move the code towards `to` at up to `v` LSB/s, then hold it there `hold` s */
static uint16_t s_code = 42429;
static void sp(uint16_t v) { s_code = v; s_pin = v; }    /* SP between two steps */
static void slew(uint16_t to, int v, uint32_t hold)
{
    while (s_code != to) {
        int d = (int)to - (int)s_code;
        if (d >  v) d =  v;
        if (d < -v) d = -v;
        s_code = (uint16_t)((int)s_code + d);
        second(s_code);
    }
    for (uint32_t i = 0; i < hold; i++) second(s_code);
}
/* Each case starts afresh: a second on another algorithm is what clears the
 * watch in the firmware too (a change of algorithm starts it afresh). */
static void reset(uint8_t algo)
{
    s_kf_lock = false; g_lars_locked = false;
    s_code = 40000;
    gCtrl.active_algo = 99; second(s_code);
    gCtrl.active_algo = algo; second(s_code);
}

static int s_fail = 0, s_n = 0;
static void check(bool ok, const char *what)
{ s_n++; if (!ok) s_fail++; printf("  %-62s %s\n", what, ok ? "ok" : "FAIL"); }

int main()
{
    /* 1. 04.10: algorithm 13 from 42429, top end, bottom end, top again */
    reset(13);
    slew(65535, 516, 40);
    check(!health_rails_alarm(), "04.10: at the top end only - quiet");
    slew(1, 516, 40);
    check(health_rails_alarm(), "...then the bottom end, no lock between - RAILS");
    slew(65535, 516, 40);
    check(health_rails_alarm(), "...and the top again - still RAILS");
    s_kf_lock = true; second(s_code);
    check(!health_rails_alarm(), "...until the loop locks");

    /* 2. a pull-in from far off: sits against the top end, then comes in */
    reset(13);
    slew(65535, 516, 600);
    slew(40960, 20, 3000);
    check(!health_rails_alarm(), "pull-in: 10 min at the top end, then home - quiet");

    /* 3. the same end twice, with an overshoot between */
    reset(11);
    slew(65535, 300, 60); slew(20000, 300, 60); slew(65535, 300, 60); slew(40960, 50, 600);
    check(!health_rails_alarm(), "the same end twice - quiet");

    /* 4. a lock between the two ends */
    reset(13);
    slew(65535, 516, 60); s_kf_lock = true; slew(40000, 516, 60); s_kf_lock = false;
    slew(1, 516, 60);
    check(!health_rails_alarm(), "top, lock, bottom - quiet");

    /* 5. a change of algorithm starts afresh */
    reset(13);
    slew(65535, 516, 60);
    gCtrl.active_algo = 11;
    slew(1, 516, 60);
    check(!health_rails_alarm(), "top on 13, bottom on 11 - quiet");

    /* 6. thirty minutes without either end ends the episode */
    reset(13);
    slew(65535, 516, 10); slew(1, 516, 10);
    check(health_rails_alarm(), "an episode...");
    slew(30000, 516, 1801);
    check(!health_rails_alarm(), "...over after 30 min away from both ends");
    slew(65535, 516, 10);
    check(!health_rails_alarm(), "...and one end after it starts nothing");

    /* 7. 30 minutes BETWEEN the ends is not a swing */
    reset(13);
    slew(1, 516, 10); slew(30000, 516, 1830); slew(65535, 516, 10);
    check(!health_rails_alarm(), "bottom, 30 min in the middle, top - quiet");

    /* 8. the operator, not the loop: SP to the bottom, later SP to the top,
     * on an algorithm that holds the code (review of build 65) */
    reset(7);
    sp(30);    slew(30, 1, 120);
    sp(65500); slew(65500, 1, 120);
    check(!health_rails_alarm(), "SP 30, later SP 65500, the loop holding - quiet");

    /* 9. ...but after an SP to one end, the loop itself running to the other */
    reset(13);
    sp(30); slew(30, 1, 5); slew(65535, 516, 10);
    check(health_rails_alarm(), "SP to the bottom, then the loop to the top - RAILS");

    /* 10. a restore between the ends (CT, LC, a span move) breaks the swing */
    reset(13);
    slew(65535, 516, 10); sp(40000); slew(1, 516, 10);
    check(!health_rails_alarm(), "top, a restore to 40000, then the bottom - quiet");

    /* 11. an SP in the middle of an episode ends it */
    reset(13);
    slew(65535, 516, 10); slew(1, 516, 10);
    check(health_rails_alarm(), "an episode, then SP 40000...");
    sp(40000); second(40000);
    check(!health_rails_alarm(), "...ends it");

    printf("railwatch: %d/%d\n", s_n - s_fail, s_n);
    return s_fail ? 1 : 0;
}
