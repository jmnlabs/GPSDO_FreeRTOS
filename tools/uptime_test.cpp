/*
 * uptime_test.cpp - host-side test for the PPS-driven uptime clock.
 *
 * Part of GPSDO v1.10.79rt.  Build and run on a PC:
 *     python3 tools/uptime_test_extract.py     # pulls the functions from the firmware
 *     g++ -O1 -Wall -Wextra -o uptime_test tools/uptime_test.cpp && ./uptime_test
 *
 * WHY THIS EXISTS
 * ---------------
 * The uptime clock has two writers - the validated PPS and, during holdover,
 * the 2 Hz crystal tick - and every bug it has had lived in the handover
 * between them. Neither of the first two attempts was wrong in a way that
 * reading the code revealed: the first gained one second at every holdover
 * boundary, the second LOST 77 seconds an hour when 2 % of pulses went
 * missing, which is worse than the free-running counter the whole change
 * exists to replace. Both were found here, in seconds, by simulating a clock
 * that is 159 ppm fast - the error measured on this hardware - and counting.
 *
 * The functions under test are extracted verbatim from gpsdo_tasks.cpp, so
 * this tests the firmware rather than a copy of it. Re-run the extractor after
 * touching uptime_tick_pps, uptime_snapshot or vUptimeTask.
 */
#include <stdint.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
typedef struct { uint16_t days; uint8_t hours,mins,secs; char time_str[9]; char days_str[5]; } Uptime_t;
volatile uint32_t gUpSecs=0, gUpPpsMs=0; volatile int32_t gMcuPpm=INT32_MIN;
static uint32_t g_ms=0; static inline uint32_t millis(){ return g_ms; }
#define UP_CLKCHK_S 1024u
/* vUptimeTask also drives the CPU-load meter once a second (build 70); that
 * is not what this tests, so it is a no-op here. */
static inline void cpu_second_tick(void) {}
#include "uptime_extracted.inc"
static double MCU_PPM=159.0; static uint32_t real_ms=0;
static void advance(uint32_t d){ real_ms+=d; g_ms=(uint32_t)(real_ms*(1.0+MCU_PPM*1e-6)); }
static void second_with_pps(){ advance(500); uptime_hold_step(); advance(500); uptime_tick_pps(); uptime_hold_step(); }
static void second_no_pps(){   advance(500); uptime_hold_step(); advance(500); uptime_hold_step(); }
static int failures = 0;
static void check(const char *what, long got, long lo, long hi){
    bool ok = (got >= lo && got <= hi);
    if (!ok) failures++;
    printf("%-24s %+7ld   %s\n", what, got, ok ? "ok" : "FAIL");
}

int main(){
    /* 1 hour of pure holdover: rate must be the crystal's, nothing lost */
    for(int i=0;i<30;i++) second_with_pps();          /* establish PPS */
    uint32_t b=gUpSecs;
    for(int i=0;i<3600;i++) second_no_pps();
    check("1 h pure holdover", gUpSecs-b, 3599, 3601);   /* crystal rate, nothing lost */

    /* PPS returns, 1 h locked */
    b=gUpSecs; for(int i=0;i<3600;i++) second_with_pps();
    check("1 h locked after that", gUpSecs-b, 3600, 3600);

    /* 20 dropout cycles: 10 s holdover, 100 s locked, repeated */
    b=gUpSecs; uint32_t real=0;
    for(int c=0;c<20;c++){
        for(int i=0;i<10;i++){ second_no_pps();  real++; }
        for(int i=0;i<100;i++){ second_with_pps(); real++; }
    }
    check("20 dropout cycles err", (long)(gUpSecs-b)-(long)real, 0, 0);

    /* scattered single missing pulses, 1 h */
    b=gUpSecs; real=0; srand(7);
    for(int i=0;i<3600;i++){ if(rand()%50==0) second_no_pps(); else second_with_pps(); real++; }
    check("1 h, 2% pulses missing", (long)(gUpSecs-b)-(long)real, 0, 0);

    /* 24 h clean, the headline case */
    b=gUpSecs; for(int i=0;i<86400;i++) second_with_pps();
    check("24 h locked", gUpSecs-b, 86400, 86400);
    check("MCU ppm measured", gMcuPpm, 157, 161);          /* true value is 159 */

    /* one pulse lost inside a window (build 78, PR #5 by Zsolt Zsiros): the
     * window that spans the gap must not publish - before, it counted 1024
     * pulses over 1025 s and reported +1135 ppm - and the next clean window
     * must publish the true value again. Since build 79 the value of the last
     * complete window stays meanwhile: SW never goes back to "measuring". */
    long worst = 0, hidden = 0;
    for(int i=0;i<500;i++) second_with_pps();
    second_no_pps();
    for(int i=0;i<1100;i++){
        second_with_pps();
        if (gMcuPpm == INT32_MIN) hidden++;
        else { long e = labs((long)gMcuPpm - 159); if (e > worst) worst = e; }
    }
    check("ppm error, lost pulse", worst, 0, 2);
    check("s hidden, lost pulse", hidden, 0, 0);
    check("MCU ppm after it", gMcuPpm, 157, 161);

    /* one pulse handled 300 ms late (build 79): intervals of 1300 and 700 ms
     * restart the window twice, and up to build 78 cleared the value, so SW
     * said "measuring" for the next 1025 s although nothing was wrong */
    worst = 0; hidden = 0;
    for(int i=0;i<200;i++) second_with_pps();
    advance(500); uptime_hold_step(); advance(800); uptime_tick_pps(); uptime_hold_step();
    advance(200); uptime_hold_step(); advance(500); uptime_tick_pps(); uptime_hold_step();
    for(int i=0;i<1100;i++){
        second_with_pps();
        if (gMcuPpm == INT32_MIN) hidden++;
        else { long e = labs((long)gMcuPpm - 159); if (e > worst) worst = e; }
    }
    check("ppm error, late pulse", worst, 0, 2);
    check("s hidden, late pulse", hidden, 0, 0);

    /* formatting */
    Uptime_t u;
    gUpSecs = 3*86400 + 4*3600 + 5*60 + 6; uptime_snapshot(&u);
    check("format days field", u.days, 3, 3);
    if (strcmp(u.time_str, "04:05:06") || strcmp(u.days_str, "003d")) {
        printf("format strings           \"%s %s\"   FAIL\n", u.days_str, u.time_str);
        failures++;
    }
    gUpSecs = 1500u*86400u; uptime_snapshot(&u);          /* 3 digits is 2.7 years */
    if (strcmp(u.days_str, "999d")) { printf("day clamp                FAIL\n"); failures++; }

    printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
